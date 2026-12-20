#include "link.h"

namespace eink {

uint16_t crc16(const uint8_t* p, int n, uint16_t crc) {
  while (n--) {
    crc ^= (uint16_t)*p++ << 8;
    for (int i = 0; i < 8; i++) crc = crc & 0x8000 ? (crc << 1) ^ 0x1021 : crc << 1;
  }
  return crc;
}

void Link::poll() {
  while (s_ && s_->available()) {
    uint8_t c = s_->read();
    switch (state_) {
      case 0: if (c == 0xA5) state_ = 1; break;
      case 1: state_ = c == 0x5A ? 2 : c == 0xA5 ? 1 : 0; got_ = 0; break;
      case 2:   // channel and length
        buf_[got_++] = c;
        if (got_ == 3) {
          need_ = buf_[1] | buf_[2] << 8;
          if (need_ > FRAME_MAX) { bad++; state_ = 0; } else { need_ += 5; state_ = 3; }
        }
        break;
      case 3:
        buf_[got_++] = c;
        if (got_ == need_) {
          state_ = 0;
          uint16_t want = buf_[need_ - 2] | buf_[need_ - 1] << 8;
          if (crc16(buf_, need_ - 2) == want) { if (handler_) handler_(buf_[0], buf_ + 3, need_ - 5); }
          else bad++;
        }
        break;
    }
  }
}

void Link::send(uint8_t channel, const uint8_t* data, int len) {
  if (!s_ || len > FRAME_MAX) return;
  uint8_t head[5] = {0xA5, 0x5A, channel, (uint8_t)len, (uint8_t)(len >> 8)};
  uint16_t crc = crc16(data, len, crc16(head + 2, 3));
  uint8_t tail[2] = {(uint8_t)crc, (uint8_t)(crc >> 8)};
  s_->write(head, 5);
  s_->write(data, len);
  s_->write(tail, 2);
}

}
