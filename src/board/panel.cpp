#include "panel.h"
#include "pins.h"
#include "turn.h"
#include <SPI.h>
#include <GxEPD2_BW.h>

namespace eink {

static GxEPD2_579_GDEY0579T93 epd(PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_RES, PIN_EPD_BUSY);
static void (*busyHook)() = nullptr;
static void busy(const void*) { if (busyHook) busyHook(); }

void Panel::begin(void (*whileBusy)()) {
  pinMode(PIN_EPD_POWER, OUTPUT);
  digitalWrite(PIN_EPD_POWER, HIGH);
  delay(50);
  SPI.begin(PIN_EPD_SCK, -1, PIN_EPD_MOSI, PIN_EPD_CS);
  epd.init(0, true, 10, false);
  busyHook = whileBusy;
  epd.setBusyCallback(busy);
  shown_ = (uint8_t*)malloc(BYTES);
  memset(shown_, 0xFF, BYTES);
  canvas.fillScreen(WHITE);
}

uint32_t Panel::show(bool full, uint32_t seenAt, const bool* hurry) {
  static_assert(W % 8 == 0, "a turned row must start on a byte");
  const uint8_t* now = canvas.getBuffer();
  const int stride = W / 8;
  const bool flipped = flip_, dark = dark_;
  bool flip = flipped;
  if (shownTall_ && (upright_ || (upright_ = (uint8_t*)malloc(BYTES)))) {
    quarter<W, H>(now, flip, upright_);
    now = upright_;
    flip = false;
  }
  const uint8_t ink = dark ? 0xFF : 0;
  if (first_ || reshaped_ || flipped != shownFlip_ || dark != shownDark_) full = true;
  int x0 = stride, x1 = -1, y0 = H, y1 = -1;   // the box that changed on the panel, x in bytes
  for (int y = 0, i = 0; y < H; y++)
    for (int x = 0; x < stride; x++, i++) {
      const uint8_t b = (flip ? reversed(now[BYTES - 1 - i]) : now[i]) ^ ink;   // turned: the last pixel comes first
      if (b == shown_[i]) continue;
      shown_[i] = b;
      if (x < x0) x0 = x;
      if (x > x1) x1 = x;
      if (y < y0) y0 = y;
      y1 = y;
    }
  if (y1 < 0 && !full) return 0;
  shownFlip_ = flipped;
  reshaped_ = false;
  shownDark_ = dark;
  uint32_t t = millis();
  if (full) {
    epd.writeImageForFullRefresh(shown_, 0, 0, W, H);
    epd.refresh(false);
    epd.writeImageAgain(shown_, 0, 0, W, H);
    partials_ = 0;
    first_ = false;
  } else {
    const int x = x0 * 8, w = (x1 - x0 + 1) * 8, h = y1 - y0 + 1;
    epd.writeImagePart(shown_, x, y0, W, H, x, y0, w, h);
    sendMs_ = millis() - t;
    while (seenAt && busyHook && !(hurry && *hurry)) {
      const int32_t wait = seenAt - waveMs_ - millis();
      if (wait <= 0 || wait > 2000) break;
      busyHook();
    }
    const uint32_t from = millis();
    epd.refresh(x, y0, w, h);
    doneAt_ = millis();
    waveMs_ = doneAt_ - from;
    epd.writeImagePartAgain(shown_, x, y0, W, H, x, y0, w, h);
    partials_++;
  }
  return millis() - t;
}

}
