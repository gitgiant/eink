// The e-paper panel: 792 x 272, black and white. Draw on `canvas` (Adafruit GFX), then show().
// Measured on the board: a full refresh takes 4.2 s and flashes; a partial update takes about
// 0.47 s whatever its size and leaves a faint ghost after some tens of them.
#pragma once
#include <Adafruit_GFX.h>

namespace eink {

const int W = 792, H = 272;
const uint16_t BLACK = 0, WHITE = 1;   // canvas colours (a set bit is white, as the panel wants)

class Panel {
 public:
  GFXcanvas1 canvas{W, H};
  // `whileBusy` is called again and again while the panel refreshes (keys and the link go there).
  void begin(void (*whileBusy)() = nullptr);
  // Puts the canvas on the panel: only the box that changed, as a partial update, or everything
  // with a full refresh if `full`. Returns the milliseconds it took, 0 if nothing had changed.
  uint32_t show(bool full = false);
  int partials() const { return partials_; }   // partial updates since the last full refresh
  static const int BYTES = (W + 7) / 8 * H;

 private:
  uint8_t* shown_ = nullptr;   // what the panel shows now
  int partials_ = 0;
  bool first_ = true;
};

}
