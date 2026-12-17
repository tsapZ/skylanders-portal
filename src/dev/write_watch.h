// Finds which game function writes a guest address, without a debugger (input script `watch` /
// `unwatch`, src/dev/input_script.h). A hardware write breakpoint (debug register 0) goes on every
// thread of the process; a vectored exception handler notes where each write came from, and
// StopWriteWatch names those places by guest function through PPCFuncMappings (host function
// containing the instruction -> its guest address). Developer tool for reverse engineering;
// Windows only.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace rex::memory {
class Memory;
}

namespace skylanders::dev {

// Watches 4 bytes at a virtual guest address; with `value`, only writes that leave that
// big-endian word there count. Each hit keeps the call chain (host frames, named by guest function
// in the log). Threads started later are not covered.
// `reads`: reads count too (debug register mode read/write instead of write).
// `snapshot` / `snapshot_words`: at the first counted hit, copy that much guest memory (e.g. the
// text a parser is reading), logged as text and words by StopWriteWatch.
void StartWriteWatch(rex::memory::Memory* memory, uint32_t guest_address,
                     std::optional<uint32_t> value = std::nullopt, bool reads = false,
                     uint32_t snapshot = 0, uint32_t snapshot_words = 0);

// Removes the breakpoint and logs every writer seen since StartWriteWatch. Ends a poll watch too.
void StopWriteWatch();

// Watches 4 bytes at a virtual guest address by polling them instead of trapping the writes: each
// time the value changes (up to `max_changes` times), the old and new value and the call chain and
// guest registers of every thread that is in recompiled code right then. The threads are opened
// beforehand and stopped the moment the value changes, so the writer is usually caught in the act;
// still less exact than StartWriteWatch, but it takes no exception at all. Keeps one CPU core busy
// while it runs.
void StartPollWatch(rex::memory::Memory* memory, uint32_t guest_address, uint32_t max_changes = 16);

// Logs where every other thread of the process is right now, `samples` times `interval_ms` apart:
// the thread's name and call chain, recompiled frames as guest functions, the others as module and
// nearest export. Shows where the game hangs without a debugger (input script `stacks`).
void LogThreadStacks(int samples = 3, int interval_ms = 250);

// The calling thread's call chain, recompiled frames as guest functions ("sub_8280A123+0x40 <-
// sub_82809DB8+0x60 <- ..."), the others as module and nearest export: for a hook that wants to
// say who called it (a game's developer tools).
std::string CurrentCallChain(int depth = 12);

// When the game really crashes (an exception nothing handles, e.g. the SDK's "Unhandled guest
// access violation"), logs the faulting thread's call chain, recompiled frames as guest functions,
// and its guest registers, so a crash in a player's log says where in the game it happened. An
// unhandled-exception filter, so exceptions the SDK or the game handle themselves never reach it;
// and a SIGABRT handler for the SDK's fatal errors (REX_FATAL ends with std::abort(), e.g. "Call
// to invalid or unregistered function", SSARecomp #42). When several threads crash at once, up to four
// of them are logged.
void InstallCrashReport(rex::memory::Memory* memory);

// Guest words the crash log shows with `name` in front, for a suspicion a crash is to settle ("frame
// memory": how full it was). Call it before InstallCrashReport; the addresses are virtual ones below
// E0000000.
void AddCrashWords(std::string name, std::vector<uint32_t> addresses);

}  // namespace skylanders::dev
