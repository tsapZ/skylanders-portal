#include "portal/jpeg_file.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

namespace skylanders::portal {
namespace {

// The order the coefficients are written in: where the n-th one stands in the block.
constexpr std::array<uint8_t, 64> kZigzag = {
    0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6,  7,  14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

// ITU T.81, annex K: how coarse each coefficient may get at quality 50, brightness and colour.
constexpr std::array<uint8_t, 64> kCoarseLuma = {
    16, 11, 10, 16, 24,  40,  51,  61,  12, 12, 14, 19, 26,  58,  60,  55,  14, 13, 16, 24, 40,  57,  69,  56,  14, 17, 22, 29, 51,  87,  80,  62,
    18, 22, 37, 56, 68,  109, 103, 77,  24, 35, 55, 64, 81,  104, 113, 92,  49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99};
constexpr std::array<uint8_t, 64> kCoarseChroma = {
    17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99};

// The same annex's code tables: how many codes of each length 1 to 16, then what they stand for.
struct CodeTable {
  std::array<uint8_t, 16> counts;
  std::array<uint8_t, 162> values;
  int size;
};
constexpr CodeTable kDcLuma = {{0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, 12};
constexpr CodeTable kDcChroma = {{0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, 12};
constexpr CodeTable kAcLuma = {
    {0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7D},
    {0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81,
     0x91, 0xA1, 0x08, 0x23, 0x42, 0xB1, 0xC1, 0x15, 0x52, 0xD1, 0xF0, 0x24, 0x33, 0x62, 0x72, 0x82, 0x09, 0x0A, 0x16, 0x17, 0x18,
     0x19, 0x1A, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48,
     0x49, 0x4A, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x73, 0x74, 0x75,
     0x76, 0x77, 0x78, 0x79, 0x7A, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8A, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99,
     0x9A, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7, 0xB8, 0xB9, 0xBA, 0xC2, 0xC3,
     0xC4, 0xC5, 0xC6, 0xC7, 0xC8, 0xC9, 0xCA, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6, 0xD7, 0xD8, 0xD9, 0xDA, 0xE1, 0xE2, 0xE3, 0xE4, 0xE5,
     0xE6, 0xE7, 0xE8, 0xE9, 0xEA, 0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8, 0xF9, 0xFA},
    162};
constexpr CodeTable kAcChroma = {
    {0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77},
    {0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22, 0x32, 0x81, 0x08,
     0x14, 0x42, 0x91, 0xA1, 0xB1, 0xC1, 0x09, 0x23, 0x33, 0x52, 0xF0, 0x15, 0x62, 0x72, 0xD1, 0x0A, 0x16, 0x24, 0x34, 0xE1, 0x25,
     0xF1, 0x17, 0x18, 0x19, 0x1A, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x43, 0x44, 0x45, 0x46, 0x47,
     0x48, 0x49, 0x4A, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x73, 0x74,
     0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8A, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97,
     0x98, 0x99, 0x9A, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7, 0xB8, 0xB9, 0xBA,
     0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7, 0xC8, 0xC9, 0xCA, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6, 0xD7, 0xD8, 0xD9, 0xDA, 0xE2, 0xE3, 0xE4,
     0xE5, 0xE6, 0xE7, 0xE8, 0xE9, 0xEA, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8, 0xF9, 0xFA},
    162};

struct Code {
  uint16_t bits = 0;
  uint8_t length = 0;
};
using Codes = std::array<Code, 256>;

constexpr Codes MakeCodes(const CodeTable& table) {
  Codes codes{};
  uint32_t code = 0;
  int at = 0;
  for (int length = 1; length <= 16; ++length, code <<= 1) {
    for (int i = 0; i < table.counts[size_t(length) - 1]; ++i) {
      codes[table.values[size_t(at++)]] = {uint16_t(code++), uint8_t(length)};
    }
  }
  return codes;
}
constexpr Codes kDcLumaCodes = MakeCodes(kDcLuma), kDcChromaCodes = MakeCodes(kDcChroma);
constexpr Codes kAcLumaCodes = MakeCodes(kAcLuma), kAcChromaCodes = MakeCodes(kAcChroma);

class Bits {
 public:
  explicit Bits(std::string& out) : out_(out) {}
  void Put(uint32_t bits, int count) {
    held_ = held_ << count | (bits & ((1u << count) - 1));
    for (count_ += count; count_ >= 8; count_ -= 8) {
      const char byte = char(held_ >> (count_ - 8) & 0xFF);
      out_ += byte;
      if (uint8_t(byte) == 0xFF) out_ += '\0';  // an FF by itself would begin a marker
    }
  }
  void Finish() {
    if (count_ > 0) Put(0x7F, 8 - count_);  // filled with ones
  }

 private:
  std::string& out_;
  uint64_t held_ = 0;
  int count_ = 0;
};

// One row or column of the cosine transform (Arai, Agui and Nakajima's); its scale is in Divisors.
void Transform(float* d, int step) {
  const auto at = [&](int i) -> float& { return d[i * step]; };
  const float s07 = at(0) + at(7), d07 = at(0) - at(7), s16 = at(1) + at(6), d16 = at(1) - at(6);
  const float s25 = at(2) + at(5), d25 = at(2) - at(5), s34 = at(3) + at(4), d34 = at(3) - at(4);
  const float a = s07 + s34, b = s07 - s34, c = s16 + s25, e = (s16 - s25 + b) * 0.707106781f;
  at(0) = a + c;
  at(4) = a - c;
  at(2) = b + e;
  at(6) = b - e;
  const float f = d34 + d25, g = (d25 + d16) * 0.707106781f, h = d16 + d07;
  const float turn = (f - h) * 0.382683433f, i = 0.541196100f * f + turn, j = 1.306562965f * h + turn;
  const float k = d07 + g, l = d07 - g;
  at(5) = l + i;
  at(3) = l - i;
  at(1) = k + j;
  at(7) = k - j;
}

// What each transformed value is multiplied with, the coarseness and the transform's scale in one.
std::array<float, 64> Divisors(const std::array<uint8_t, 64>& coarse) {
  constexpr float kScale[8] = {1.0f, 1.387039845f, 1.306562965f, 1.175875602f, 1.0f, 0.785694958f, 0.541196100f, 0.275899379f};
  std::array<float, 64> out;
  for (size_t i = 0; i < 64; ++i) out[i] = 1.0f / (float(coarse[i]) * kScale[i / 8] * kScale[i % 8] * 8.0f);
  return out;
}

std::array<uint8_t, 64> Coarseness(const std::array<uint8_t, 64>& at_50, int quality) {
  const int scale = quality < 50 ? 5000 / quality : 200 - quality * 2;
  std::array<uint8_t, 64> out;
  for (size_t i = 0; i < 64; ++i) out[i] = uint8_t(std::clamp((int(at_50[i]) * scale + 50) / 100, 1, 255));
  return out;
}

// How many bits `value` needs, and the bits the format writes for it.
std::pair<int, uint32_t> Magnitude(int value) {
  int bits = 0;
  for (int rest = std::abs(value); rest; rest >>= 1) ++bits;
  return {bits, uint32_t(value < 0 ? value - 1 : value)};
}

void PutBlock(Bits& bits, float* block, const std::array<float, 64>& divisors, int& before, const Codes& dc, const Codes& ac) {
  for (int row = 0; row < 8; ++row) Transform(block + row * 8, 1);
  for (int column = 0; column < 8; ++column) Transform(block + column, 8);
  std::array<int, 64> values;
  // 1023: more has no code (only at the highest qualities).
  for (size_t i = 0; i < 64; ++i) values[i] = std::clamp(int(std::lround(block[kZigzag[i]] * divisors[kZigzag[i]])), -1023, 1023);

  const auto [length, rest] = Magnitude(values[0] - before);
  before = values[0];
  bits.Put(dc[size_t(length)].bits, dc[size_t(length)].length);
  if (length) bits.Put(rest, length);

  int zeros = 0;
  for (size_t i = 1; i < 64; ++i) {
    if (values[i] == 0) {
      ++zeros;
      continue;
    }
    for (; zeros >= 16; zeros -= 16) bits.Put(ac[0xF0].bits, ac[0xF0].length);
    const auto [size, digits] = Magnitude(values[i]);
    const Code& code = ac[size_t(zeros << 4 | size)];
    bits.Put(code.bits, code.length);
    bits.Put(digits, size);
    zeros = 0;
  }
  if (zeros) bits.Put(ac[0].bits, ac[0].length);
}

void Put16(std::string& out, int value) {
  out += char(value >> 8 & 0xFF);
  out += char(value & 0xFF);
}

void PutCodeTable(std::string& out, int id, const CodeTable& table) {
  out += char(id);
  out.append(reinterpret_cast<const char*>(table.counts.data()), table.counts.size());
  out.append(reinterpret_cast<const char*>(table.values.data()), size_t(table.size));
}

}  // namespace

std::string EncodeJpeg(int width, int height, std::span<const uint8_t> rgba, int quality) {
  if (width <= 0 || height <= 0 || width > 0xFFFF || height > 0xFFFF || rgba.size() < size_t(width) * size_t(height) * 4) return {};
  quality = std::clamp(quality, 1, 100);
  const int half = quality < 90 ? 2 : 1;  // colour at half the size
  const std::array<uint8_t, 64> coarse[2] = {Coarseness(kCoarseLuma, quality), Coarseness(kCoarseChroma, quality)};
  const std::array<float, 64> divisors[2] = {Divisors(coarse[0]), Divisors(coarse[1])};

  std::string out;
  out.reserve(size_t(width) * size_t(height) / 4 + 1024);
  out += "\xFF\xD8\xFF\xE0";
  Put16(out, 16);
  out.append("JFIF\0\1\1\0\0\1\0\1\0\0", 14);
  out += "\xFF\xDB";
  Put16(out, 2 + 2 * 65);
  for (int table = 0; table < 2; ++table) {
    out += char(table);
    for (const uint8_t at : kZigzag) out += char(coarse[table][at]);
  }
  out += "\xFF\xC0";
  Put16(out, 17);
  out += '\x08';
  Put16(out, height);
  Put16(out, width);
  out += '\x03';
  for (int part = 0; part < 3; ++part) {
    out += char(part + 1);
    out += char(part == 0 ? half << 4 | half : 0x11);
    out += char(part == 0 ? 0 : 1);
  }
  out += "\xFF\xC4";
  Put16(out, 2 + 4 * 17 + 2 * 12 + 2 * 162);
  PutCodeTable(out, 0x00, kDcLuma);
  PutCodeTable(out, 0x10, kAcLuma);
  PutCodeTable(out, 0x01, kDcChroma);
  PutCodeTable(out, 0x11, kAcChroma);
  out += "\xFF\xDA";
  Put16(out, 12);
  out.append("\3\1\0\2\x11\3\x11\0\x3F\0", 10);

  Bits bits(out);
  int before[3] = {};
  const int side = 8 * half;
  // One square of `side` pixels at a time: its brightness blocks, then the two colours'.
  std::array<float, 256> luma, blue, red;
  for (int top = 0; top < height; top += side) {
    for (int left = 0; left < width; left += side) {
      for (int y = 0; y < side; ++y) {
        const uint8_t* row = rgba.data() + size_t(std::min(top + y, height - 1)) * size_t(width) * 4;
        for (int x = 0; x < side; ++x) {
          const uint8_t* pixel = row + size_t(std::min(left + x, width - 1)) * 4;
          const float r = pixel[0], g = pixel[1], b = pixel[2];
          const size_t at = size_t(y * side + x);
          luma[at] = 0.299f * r + 0.587f * g + 0.114f * b - 128.0f;
          blue[at] = -0.168736f * r - 0.331264f * g + 0.5f * b;
          red[at] = 0.5f * r - 0.418688f * g - 0.081312f * b;
        }
      }
      float block[64];
      for (int by = 0; by < half; ++by) {
        for (int bx = 0; bx < half; ++bx) {
          for (int i = 0; i < 64; ++i) block[i] = luma[size_t((by * 8 + i / 8) * side + bx * 8 + i % 8)];
          PutBlock(bits, block, divisors[0], before[0], kDcLumaCodes, kAcLumaCodes);
        }
      }
      for (int part = 1; part < 3; ++part) {
        const std::array<float, 256>& colour = part == 1 ? blue : red;
        for (int i = 0; i < 64; ++i) {
          const size_t at = size_t((i / 8) * half * side + (i % 8) * half);
          block[i] = half == 1 ? colour[at]
                               : (colour[at] + colour[at + 1] + colour[at + size_t(side)] + colour[at + size_t(side) + 1]) * 0.25f;
        }
        PutBlock(bits, block, divisors[1], before[part], kDcChromaCodes, kAcChromaCodes);
      }
    }
  }
  bits.Finish();
  out += "\xFF\xD9";
  return out;
}

void ShrinkToWidth(int& width, int& height, std::vector<uint8_t>& rgba, int to_width) {
  if (to_width <= 0 || width <= to_width || height <= 0 || rgba.size() < size_t(width) * size_t(height) * 4) return;
  const int to_height = std::max(1, int((int64_t(height) * to_width + width / 2) / width));
  std::vector<uint8_t> out(size_t(to_width) * size_t(to_height) * 4);
  for (int y = 0; y < to_height; ++y) {
    const int y0 = int(int64_t(y) * height / to_height), y1 = std::max(y0 + 1, int(int64_t(y + 1) * height / to_height));
    for (int x = 0; x < to_width; ++x) {
      const int x0 = int(int64_t(x) * width / to_width), x1 = std::max(x0 + 1, int(int64_t(x + 1) * width / to_width));
      uint32_t sum[4] = {};
      for (int from_y = y0; from_y < y1; ++from_y) {
        const uint8_t* pixel = rgba.data() + (size_t(from_y) * size_t(width) + size_t(x0)) * 4;
        for (int from_x = x0; from_x < x1; ++from_x, pixel += 4) {
          for (int c = 0; c < 4; ++c) sum[c] += pixel[c];
        }
      }
      const uint32_t count = uint32_t((y1 - y0) * (x1 - x0));
      uint8_t* to = out.data() + (size_t(y) * size_t(to_width) + size_t(x)) * 4;
      for (int c = 0; c < 4; ++c) to[c] = uint8_t((sum[c] + count / 2) / count);
    }
  }
  rgba = std::move(out);
  width = to_width;
  height = to_height;
}

}  // namespace skylanders::portal
