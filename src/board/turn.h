// The canvas as the panel wants it: 792 x 272, a byte for eight pixels from left to right.
#pragma once
#include <stdint.h>

namespace eink {

inline uint8_t reversed(uint8_t b) {
  b = b >> 4 | b << 4;
  b = (b & 0xCC) >> 2 | (b & 0x33) << 2;
  return (b & 0xAA) >> 1 | (b & 0x55) << 1;
}

// An upright picture (H wide, W high) turned by a quarter. Its top lands at the panel's left with its left side at the
// bottom, or with !flip the other way round.
template <int W, int H> void quarter(const uint8_t* from, bool flip, uint8_t* to) {
  const int across = H / 8, stride = W / 8;
  for (int v = 0; v < W; v += 8)
    for (int k = 0; k < across; k++) {   // blocks of eight by eight
      uint8_t row[8];
      for (int j = 0; j < 8; j++) row[j] = from[(v + j) * across + k];
      for (int u = 0; u < 8; u++) {
        uint8_t b = 0;
        for (int j = 0; j < 8; j++) b |= (row[j] >> (7 - u) & 1) << (7 - j);
        const int x = k * 8 + u;
        if (flip) to[(H - 1 - x) * stride + v / 8] = b;
        else to[x * stride + stride - 1 - v / 8] = reversed(b);
      }
    }
}

}
