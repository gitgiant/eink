// The e-paper panel: 792 x 272, black and white. Draw on `canvas` (Adafruit GFX), then show().
// Measured on the board: a full refresh takes 4.2 s and flashes; a partial update takes about
// 0.47 s whatever its size and leaves a faint ghost after some tens of them.
#pragma once
#include <Adafruit_GFX.h>

namespace eink {

const int W = 792, H = 272;
const uint16_t BLACK = 0, WHITE = 1;   // canvas colours (a set bit is white, as the panel wants)

// W x H, or upright H x W in the same memory: draw by width() and height().
class Canvas : public GFXcanvas1 {
 public:
  Canvas() : GFXcanvas1(W, H) {}
  void tall(bool on) { WIDTH = _width = on ? H : W; HEIGHT = _height = on ? W : H; setTextWrap(!on); }
};

class Panel {
 public:
  Canvas canvas;
  // `whileBusy` is called again and again while the panel refreshes (keys and the link go there).
  void begin(void (*whileBusy)() = nullptr);
  // Puts the canvas on the panel: only the box that changed, as a partial update, or everything
  // with a full refresh if `full`. Returns the milliseconds it took, 0 if nothing had changed.
  // seenAt: when a partial update should be done (millis; 0: as soon as it can). Everything is sent before, then it waits
  // for the moment, but not once *hurry is true.
  uint32_t show(bool full = false, uint32_t seenAt = 0, const bool* hurry = nullptr);
  uint32_t doneAt() const { return doneAt_; }   // when the last partial update was seen (millis),
  uint32_t sendMs() const { return sendMs_; }   // how long sending it took,
  uint32_t waveMs() const { return waveMs_; }   // and the panel itself
  // Turns the picture by 180 degrees, for a panel mounted the other way up. The canvas stays as it
  // is; the next show() is a full refresh. May be called from another task, and before begin().
  void flip(bool on) { flip_ = on; }
  bool flipped() const { return flip_; }
  // White on black. As flip(): the canvas stays as it is, and the next show() is a full refresh.
  void dark(bool on) { dark_ = on; }
  bool isDark() const { return dark_; }
  // For a panel mounted upright: the canvas is 272 x 792 from the next shape() on. flip() turns that by 180 degrees too.
  void tall(bool on) { tall_ = on; }
  bool isTall() const { return tall_; }
  bool shape() {   // before drawing, by the task that draws: true if the canvas has another shape now
    const bool on = tall_;
    if (on == shownTall_) return false;
    canvas.tall(shownTall_ = on);
    return reshaped_ = true;
  }
  bool turned() const { return tall_ != shownTall_ || reshaped_ || flip_ != shownFlip_ || dark_ != shownDark_; }   // flipped, darkened or set upright since the last show()
  int partials() const { return partials_; }   // partial updates since the last full refresh
  static const int BYTES = (W + 7) / 8 * H;

 private:
  uint8_t* upright_ = nullptr;   // the upright canvas as the panel has it
  uint8_t* shown_ = nullptr;   // what the panel shows now, as the panel has it (turned if flipped, inverted if dark)
  volatile bool flip_ = false, dark_ = false, tall_ = false;
  bool shownFlip_ = false, shownDark_ = false, shownTall_ = false, reshaped_ = false;   // shownTall_: the canvas is
  int partials_ = 0;
  uint32_t doneAt_ = 0, sendMs_ = 0, waveMs_ = 430;
  bool first_ = true;
};

}
