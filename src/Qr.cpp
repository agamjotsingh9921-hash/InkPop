#include "Qr.h"

#include <cstring>

namespace inkpop {
namespace {
// Level L, versions 1..5: data and error-correction codewords (one block each).
constexpr int kData[6] = {0, 19, 34, 55, 80, 108};
constexpr int kEcc[6] = {0, 7, 10, 15, 20, 26};

uint8_t gfMul(uint8_t a, uint8_t b) {
  int r = 0;
  for (int i = 7; i >= 0; --i) {
    r = (r << 1) ^ ((r >> 7) * 0x11D);
    r ^= ((b >> i) & 1) * a;
  }
  return static_cast<uint8_t>(r);
}

// Reed-Solomon error-correction codewords for `data`.
void reedSolomon(const uint8_t* data, int len, int degree, uint8_t* out) {
  uint8_t divisor[32] = {};
  divisor[degree - 1] = 1;
  uint8_t root = 1;
  for (int i = 0; i < degree; ++i) {
    for (int j = 0; j < degree; ++j) {
      divisor[j] = gfMul(divisor[j], root);
      if (j + 1 < degree) divisor[j] ^= divisor[j + 1];
    }
    root = gfMul(root, 0x02);
  }
  memset(out, 0, degree);
  for (int i = 0; i < len; ++i) {
    const uint8_t factor = data[i] ^ out[0];
    memmove(out, out + 1, degree - 1);
    out[degree - 1] = 0;
    for (int j = 0; j < degree; ++j) out[j] ^= gfMul(divisor[j], factor);
  }
}
}  // namespace

void QrCode::setFunction(int x, int y, bool dark) {
  modules_[y][x] = dark;
  function_[y][x] = true;
}

void QrCode::drawFinder(int cx, int cy) {
  for (int dy = -4; dy <= 4; ++dy) {
    for (int dx = -4; dx <= 4; ++dx) {
      const int x = cx + dx, y = cy + dy;
      if (x < 0 || y < 0 || x >= size_ || y >= size_) continue;
      const int d = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy);
      setFunction(x, y, d != 2 && d != 4);
    }
  }
}

void QrCode::drawAlignment(int cx, int cy) {
  for (int dy = -2; dy <= 2; ++dy) {
    for (int dx = -2; dx <= 2; ++dx) {
      const int d = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy);
      setFunction(cx + dx, cy + dy, d != 1);
    }
  }
}

void QrCode::drawFormat() {
  // Level L (format bits 01), mask 0.
  const int data = (1 << 3) | 0;
  int rem = data;
  for (int i = 0; i < 10; ++i) rem = (rem << 1) ^ ((rem >> 9) * 0x537);
  const int bits = ((data << 10) | rem) ^ 0x5412;
  auto bit = [&](int i) { return ((bits >> i) & 1) != 0; };
  for (int i = 0; i <= 5; ++i) setFunction(8, i, bit(i));
  setFunction(8, 7, bit(6));
  setFunction(8, 8, bit(7));
  setFunction(7, 8, bit(8));
  for (int i = 9; i < 15; ++i) setFunction(14 - i, 8, bit(i));
  for (int i = 0; i < 8; ++i) setFunction(size_ - 1 - i, 8, bit(i));
  for (int i = 8; i < 15; ++i) setFunction(8, size_ - 15 + i, bit(i));
  setFunction(8, size_ - 8, true);  // the dark module
}

bool QrCode::encode(const char* text) {
  const int len = static_cast<int>(strlen(text));
  int version = 1;
  while (version <= 5 && 4 + 8 + 8 * len > kData[version] * 8) ++version;
  if (version > 5) return false;
  size_ = 17 + 4 * version;
  memset(modules_, 0, sizeof(modules_));
  memset(function_, 0, sizeof(function_));

  // Data codewords: byte mode, length, bytes, terminator, padding.
  uint8_t code[134] = {};
  const int dataLen = kData[version];
  int bitPos = 0;
  auto put = [&](uint32_t value, int count) {
    for (int i = count - 1; i >= 0; --i, ++bitPos) {
      if ((value >> i) & 1) code[bitPos >> 3] |= static_cast<uint8_t>(0x80 >> (bitPos & 7));
    }
  };
  put(0x4, 4);
  put(static_cast<uint32_t>(len), 8);
  for (int i = 0; i < len; ++i) put(static_cast<uint8_t>(text[i]), 8);
  const int capacity = dataLen * 8;
  put(0, capacity - bitPos < 4 ? capacity - bitPos : 4);
  bitPos = (bitPos + 7) & ~7;
  for (uint8_t pad = 0xEC; bitPos < capacity; pad ^= 0xEC ^ 0x11) put(pad, 8);
  reedSolomon(code, dataLen, kEcc[version], code + dataLen);
  const int total = dataLen + kEcc[version];

  // Function patterns.
  for (int i = 0; i < size_; ++i) {
    setFunction(6, i, i % 2 == 0);
    setFunction(i, 6, i % 2 == 0);
  }
  drawFinder(3, 3);
  drawFinder(size_ - 4, 3);
  drawFinder(3, size_ - 4);
  if (version >= 2) drawAlignment(size_ - 7, size_ - 7);
  drawFormat();

  // Data in the zigzag order, then mask 0 ((x + y) even flips).
  int i = 0;
  for (int right = size_ - 1; right >= 1; right -= 2) {
    if (right == 6) right = 5;
    for (int vert = 0; vert < size_; ++vert) {
      for (int j = 0; j < 2; ++j) {
        const int x = right - j;
        const bool upward = ((right + 1) & 2) == 0;
        const int y = upward ? size_ - 1 - vert : vert;
        if (function_[y][x]) continue;
        if (i < total * 8) {
          modules_[y][x] = ((code[i >> 3] >> (7 - (i & 7))) & 1) != 0;
          ++i;
        }
        if ((x + y) % 2 == 0) modules_[y][x] = !modules_[y][x];
      }
    }
  }
  return true;
}

}  // namespace inkpop
