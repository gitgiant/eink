// Frames over a serial line: A5 5A, channel, length (uint16, low byte first), payload, CRC-16
// (CCITT, over channel, length and payload; low byte first). Noise between frames is skipped.
// Channel 0 carries the terminal's own messages (JSON, see ui.h); 254 is a screenshot in parts;
// the rest are free for a host's own streams.
#pragma once
#include <Arduino.h>

namespace eink {

const int FRAME_MAX = 4096;
const uint8_t CH_UI = 0, CH_SHOT = 254;

class Link {
 public:
  typedef void (*Handler)(uint8_t channel, const uint8_t* data, int len);
  void begin(Stream& s, Handler h) { s_ = &s; handler_ = h; }
  void poll();
  void send(uint8_t channel, const uint8_t* data, int len);
  void send(uint8_t channel, const String& text) { send(channel, (const uint8_t*)text.c_str(), text.length()); }
  uint32_t bad = 0;   // frames dropped for a wrong check value or length

 private:
  Stream* s_ = nullptr;
  Handler handler_ = nullptr;
  uint8_t buf_[FRAME_MAX + 5];   // channel, length, payload, CRC
  int state_ = 0, got_ = 0, need_ = 0;
};

uint16_t crc16(const uint8_t* p, int n, uint16_t crc = 0xFFFF);

}
