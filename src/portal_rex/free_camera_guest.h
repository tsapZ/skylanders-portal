// For the games' free camera hooks (free_camera.h): the game's own functions (its ray against the level) called from a
// hook, and what the hooks read from its memory.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>

#include <rex/memory/utils.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include "portal_rex/free_camera_matrix.h"

namespace skylanders::free_camera {

inline uint32_t Load32(const uint8_t* base, uint32_t address) {
  return rex::memory::load_and_swap<uint32_t>(base + address);
}
inline void Store32(uint8_t* base, uint32_t address, uint32_t v) { rex::memory::store_and_swap<uint32_t>(base + address, v); }
inline bool HeapPointer(uint32_t v) { return v >= 0x40000000 && v < 0xC0000000; }

// Committed, readable guest memory: for a chain read beside the game's own code, whose objects may be gone.
inline bool Readable(uint32_t address, uint32_t length) {
  if (!HeapPointer(address)) return false;
  auto* memory = rex::system::kernel_state() ? rex::system::kernel_memory() : nullptr;
  auto* heap = memory ? memory->LookupHeap(address) : nullptr;
  rex::memory::HeapAllocationInfo info{};
  if (!heap || !heap->QueryRegionInfo(address, &info)) return false;
  return (info.state & rex::memory::kMemoryAllocationCommit) && (info.protect & rex::memory::kMemoryProtectRead) &&
         uint64_t(address) + length <= uint64_t(info.base_address) + info.region_size;
}

// The registers and the game's floating-point mode, put back at the end; between, a stack frame of its own under the
// hooked function's, with `Scratch` bytes for the call's structures (16-byte aligned, zeroed).
template <uint32_t Scratch>
class GuestCall {
 public:
  GuestCall(PPCContext& ctx, uint8_t* base) : ctx_(ctx), saved_(ctx) {
    const uint32_t frame = (ctx.r1.u32 - 0x100 - ((Scratch + 15) & ~15u) - 0x100) & ~0xFu;
    Store32(base, frame, ctx.r1.u32);  // the back chain, as stwu leaves it
    scratch_ = frame + 0x100;
    std::memset(base + scratch_, 0, Scratch);
    ctx.r1.u64 = frame;
  }
  ~GuestCall() {
    ctx_ = saved_;
    ctx_.fpscr.restoreGuestBits(saved_.fpscr.csr);
  }
  GuestCall(const GuestCall&) = delete;
  GuestCall& operator=(const GuestCall&) = delete;
  uint32_t scratch() const { return scratch_; }

 private:
  PPCContext& ctx_;
  const PPCContext saved_;
  uint32_t scratch_ = 0;
};

inline void StoreVec4(uint8_t* base, uint32_t address, Vec3 v, float w) {
  StoreFloat(base, address, v.x), StoreFloat(base, address + 4, v.y), StoreFloat(base, address + 8, v.z),
      StoreFloat(base, address + 12, w);
}

// Giants' and Trap Team's ray (r3 from, r4 to, r5 the normal; f1 the distance, 3.4e38 for no hit).
template <class Function>
RayHit CastTfbRayOnce(PPCContext& ctx, uint8_t* base, const Space& space, const Vec3& from, const Vec3& to, Function* function) {
  GuestCall<0x30> call(ctx, base);
  const uint32_t at = call.scratch();
  const Vec3 a = space.ToGame(from), b = space.ToGame(to);
  StoreVec4(base, at, a, 1);
  StoreVec4(base, at + 0x10, b, 1);
  ctx.r3.u64 = at;
  ctx.r4.u64 = at + 0x10;
  ctx.r5.u64 = at + 0x20;
  ctx.r6.u64 = ctx.r7.u64 = ctx.r8.u64 = 0;
  function(ctx, base);
  const float distance = float(ctx.f1.f64);
  const Vec3 way{b.x - a.x, b.y - a.y, b.z - a.z};
  const float length = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
  RayHit hit;
  if (!(distance >= 0) || !(distance <= length * 1.001f) || length <= 0) return hit;
  const float t = distance / length;
  hit.hit = true;
  hit.point = space.ToWorld({a.x + way.x * t, a.y + way.y * t, a.z + way.z * t});
  hit.normal = space.AxisToWorld(LoadVec3(base, at + 0x20));
  return hit;
}

// The game's ray finds nothing at all when its end lies outside the level's bounds (the camera past a cliff's edge, the
// cliff between them unseen: 2026-12-26, Giants' first level). So a long miss is asked again for its nearer parts.
template <class Function>
RayHit CastTfbRay(PPCContext& ctx, uint8_t* base, const Space& space, const Vec3& from, const Vec3& to, Function* function) {
  RayHit hit = CastTfbRayOnce(ctx, base, space, from, to, function);
  const Vec3 way{to.x - from.x, to.y - from.y, to.z - from.z};
  if (hit.hit || std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z) < 3.0f) return hit;
  for (const float part : {0.7f, 0.4f}) {
    hit = CastTfbRayOnce(ctx, base, space, from, {from.x + way.x * part, from.y + way.y * part, from.z + way.z * part}, function);
    if (hit.hit) break;
  }
  return hit;
}

// SuperChargers' and Imaginators' ray through Havok's world: r3 the game's query object, r4 Havok's collector, v1 from, v2 to,
// in metres. A query of zeros but for its filter (+148) asks for the plain thing. The collector as the game builds it for its
// own queries: its class's table, +16 how far still counts (a vector of a huge number), +32 where the hits go (96 bytes
// each: the normal at +16, the share of the way at +32), +36 their room in the high half and 2 for sorted, +40 their count.
template <class Function>
RayHit CastHavokRay(PPCContext& ctx, uint8_t* base, const Space& space, const Vec3& from, const Vec3& to, Function* function,
                    uint32_t collector_class, uint32_t filter) {
  constexpr uint32_t kHits = 8, kHit = 96, kQuery = 0x140, kCollector = 0x40, kHuge = 0x5F7FFFF0;
  constexpr float kMetres = 0.0254f;
  RayHit hit;
  GuestCall<kQuery + kCollector + kHits * kHit> call(ctx, base);
  const uint32_t query = call.scratch(), collector = query + kQuery, hits = collector + kCollector;
  Store32(base, query + 148, filter);
  Store32(base, collector, collector_class);
  for (uint32_t i = 0; i < 4; ++i) Store32(base, collector + 16 + 4 * i, kHuge);
  Store32(base, collector + 32, hits);
  Store32(base, collector + 36, (kHits << 16) | 2);
  for (uint32_t i = 0; i < kHits; ++i) {
    const uint32_t at = hits + i * kHit;
    Store32(base, at + 32, kHuge);
    for (const uint32_t body : {40u, 64u}) {
      Store32(base, at + body, 0x7FFFFFFF);
      Store32(base, at + body + 4, 0xFFFF0000);
      Store32(base, at + body + 8, 0xFFFFFFFF);
    }
  }
  const Vec3 a = space.ToGame(from), b = space.ToGame(to);
  auto vector = [](auto& v, const Vec3& p) {  // the registers hold the guest's words last first
    v.f32[3] = p.x * kMetres, v.f32[2] = p.y * kMetres, v.f32[1] = p.z * kMetres, v.f32[0] = 0;
  };
  vector(ctx.v1, a);
  vector(ctx.v2, b);
  ctx.r3.u64 = query;
  ctx.r4.u64 = collector;
  function(ctx, base);
  const uint32_t count = std::min<uint32_t>(rex::memory::load_and_swap<uint16_t>(base + collector + 40), kHits);
  float nearest = 2;
  for (uint32_t i = 0; i < count; ++i) {
    const float share = LoadFloat(base, hits + i * kHit + 32);
    if (!(share >= 0 && share <= 1) || share >= nearest) continue;
    nearest = share;
    hit.normal = space.AxisToWorld(LoadVec3(base, hits + i * kHit + 16));
  }
  if (nearest > 1) return hit;
  hit.hit = true;
  hit.point = {from.x + (to.x - from.x) * nearest, from.y + (to.y - from.y) * nearest, from.z + (to.z - from.z) * nearest};
  return hit;
}

}  // namespace skylanders::free_camera
