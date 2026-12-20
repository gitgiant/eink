#include "panel.h"
#include "pins.h"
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

uint32_t Panel::show(bool full) {
  const uint8_t* now = canvas.getBuffer();
  const int stride = (W + 7) / 8;
  if (first_) full = true;
  int x0 = stride, x1 = -1, y0 = H, y1 = -1;   // the box that changed, x in bytes
  for (int y = 0; y < H; y++) {
    const uint8_t *a = now + y * stride, *b = shown_ + y * stride;
    if (!memcmp(a, b, stride)) continue;
    if (y < y0) y0 = y;
    y1 = y;
    for (int x = 0; x < stride; x++)
      if (a[x] != b[x]) { if (x < x0) x0 = x; if (x > x1) x1 = x; }
  }
  if (y1 < 0 && !full) return 0;
  uint32_t t = millis();
  if (full) {
    epd.writeImageForFullRefresh(now, 0, 0, W, H);
    epd.refresh(false);
    epd.writeImageAgain(now, 0, 0, W, H);
    partials_ = 0;
    first_ = false;
  } else {
    int x = x0 * 8, w = (x1 - x0 + 1) * 8, h = y1 - y0 + 1;
    if (x + w > W) w = W - x;
    epd.writeImagePart(now, x, y0, W, H, x, y0, w, h);
    epd.refresh(x, y0, w, h);
    epd.writeImagePartAgain(now, x, y0, W, H, x, y0, w, h);
    partials_++;
  }
  memcpy(shown_, now, BYTES);
  return millis() - t;
}

}
