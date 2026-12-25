#include "ink.h"
#include <Fonts/FreeSans9pt7b.h>

namespace eink {

static const uint8_t DOTS[8][8] = {   // ordered dither (Bayer)
    {0, 32, 8, 40, 2, 34, 10, 42},  {48, 16, 56, 24, 50, 18, 58, 26}, {12, 44, 4, 36, 14, 46, 6, 38},
    {60, 28, 52, 20, 62, 30, 54, 22}, {3, 35, 11, 43, 1, 33, 9, 41},  {51, 19, 59, 27, 49, 17, 57, 25},
    {15, 47, 7, 39, 13, 45, 5, 37}, {63, 31, 55, 23, 61, 29, 53, 21}};

// What is picked: grey dots behind what stands there already, from `from` 64ths of ink at the left to `to` at the right,
// with a clear rim of 3 pixels around everything drawn.
void glow(GFXcanvas1& c, int x, int y, int w, int h, int from, int to) {
  const int B = c.width() / 8, x1 = min(x + w, (int)c.width()), y1 = min(y + h, (int)c.height());
  static uint8_t* was = nullptr;   // as it was before the dots; so big that malloc takes it from PSRAM
  if (!was && !(was = (uint8_t*)malloc(Panel::BYTES))) return;
  memcpy(was + y * B, c.getBuffer() + y * B, (y1 - y) * B);
  for (int j = y; j < y1; j++) {
    uint8_t paper[W / 8];   // a bit is off where one of the seven rows has ink
    memset(paper, 0xFF, B);
    for (int r = max(j - 3, y); r <= min(j + 3, y1 - 1); r++)
      for (int k = x >> 3; k <= (x1 - 1) >> 3; k++) paper[k] &= was[r * B + k];
    uint8_t* line = c.getBuffer() + j * B;
    int ink = x - 9;        // the last column with ink, up to 3 to the right
    for (int i = x - 3; i < x1; i++) {
      const int k = i + 3;
      if (k < x1 && !(paper[k >> 3] & 0x80 >> (k & 7))) ink = k;
      if (i >= x && ink < i - 3 && from + (to - from) * (i - x) / w > DOTS[j & 7][i & 7]) line[i >> 3] &= ~(0x80 >> (i & 7));
    }
  }
}

int textWidth(GFXcanvas1& c, const String& s) {
  if (!s.length()) return 0;
  int16_t x, y; uint16_t w, h;
  c.getTextBounds(s, 0, 0, &x, &y, &w, &h);
  return w + x;
}
static const char* const SYMBOLS[] = {"○", "△", "□", "✕", "▶", "■", "●"};
// The same for text that may hold symbols, `size` high.
int symbolsWidth(GFXcanvas1& c, String s, int size) {
  int symbols = 0;
  for (const char* one : SYMBOLS) for (int at; (at = s.indexOf(one)) >= 0; symbols++) s = s.substring(0, at) + s.substring(at + 3);
  return textWidth(c, s) + symbols * (size + 4);
}

// The symbols the fonts do not have, `size` high, standing on the baseline y. Returns the width.
static int symbol(GFXcanvas1& c, int which, int x, int y, int size, uint16_t ink) {
  const int r = size / 2, top = y - size, right = x + size;
  if (which == 4) { c.fillTriangle(x + 1, top, x + 1, y, right, y - r, ink); return size + 1; }
  if (which == 5) { c.fillRect(x + 1, top + 1, size - 1, size - 1, ink); return size + 1; }
  if (which == 6) { c.fillCircle(x + r, y - r, r, ink); return size + 1; }
  for (int i = 0; i < 2; i++) {   // two pixels thick
    if (which == 0) c.drawCircle(x + r, y - r, r - i, ink);
    else if (which == 1) c.drawTriangle(x + r, top + 2 * i, x + i + i / 2, y - i, right - i - i / 2, y - i, ink);
    else if (which == 2) c.drawRect(x + i, top + i, size + 1 - 2 * i, size + 1 - 2 * i, ink);
    else { c.drawLine(x + i, top, right, y - i, ink); c.drawLine(x, top + i, right - i, y, ink);
           c.drawLine(right - i, top, x, y - i, ink); c.drawLine(right, top + i, x + i, y, ink); }
  }
  return size + 1;
}

// Text that may hold symbols, in the font that is set. `size`: how high they are. Returns where it ends.
int printText(GFXcanvas1& c, const String& s, int x, int y, int size, uint16_t ink) {
  c.setCursor(x, y);
  for (const char* p = s.c_str(); *p;) {
    int which = -1;
    if ((uint8_t)*p >= 0x80)
      for (int i = 0; i < 7; i++) if (!strncmp(p, SYMBOLS[i], 3)) which = i;
    if (which < 0) { c.print(*p++); continue; }
    c.setCursor(c.getCursorX() + 1 + symbol(c, which, c.getCursorX() + 1, y, size, ink) + 2, y);
    p += 3;
  }
  return c.getCursorX();
}

void printTight(GFXcanvas1& c, const String& s, int x, int y, int room, uint16_t ink) {
  const int over = textWidth(c, s) - room, letters = s.length();
  c.setTextColor(ink);
  c.setCursor(x, y);
  for (int i = 0, less = 0; i < letters; i++) {
    c.print(s[i]);
    if (over > less && (i + 1) * min(over, letters) / letters > less) c.setCursor(c.getCursorX() - 1, y), less++;
  }
}

// Text about buttons: [x] as a key cap, | goes on at x + column.
void printKeys(GFXcanvas1& c, const String& s, int x, int y, int column, uint16_t ink) {
  const int from = x;
  c.setFont(&FreeSans9pt7b);
  for (int at = 0, n = s.length(); at < n;) {
    if (s[at] == '|') { x = max(x + 6, from + column); at++; continue; }
    const int close = s[at] == '[' ? s.indexOf(']', at) : -1;
    if (close > 0) {
      const int end = printText(c, s.substring(at + 1, close), x + 6, y, 11, ink) + 5;
      c.drawRoundRect(x, y - 17, end - x, 23, 4, ink);
      x = end + 1;
      at = close + 1;
      continue;
    }
    int next = at + 1;
    while (next < n && s[next] != '[' && s[next] != '|') next++;
    x = printText(c, s.substring(at, next), x, y, 11, ink);
    at = next;
  }
}

// A bar across the screen that fades in dots from black (left of x0) to white (right of x1), a line on top.
void shade(GFXcanvas1& c, int y, int h, int x0, int x1) {
  if (x1 <= x0) x1 = x0 + 1;
  c.fillRect(0, y, x0, h, BLACK);
  c.fillRect(x1, y, c.width() - x1, h, WHITE);
  for (int j = 0; j < h; j++)
    for (int x = x0; x < x1; x++) c.drawPixel(x, y + j, (x - x0) * 64 / (x1 - x0) > DOTS[j & 7][x & 7] ? WHITE : BLACK);
  c.drawFastHLine(0, y, c.width(), BLACK);
}

// Puts texts over a picture: `text` has them alone, as the canvas had them before the picture was drawn on it. A rim of
// 4 pixels around them is cleared.
void overlay(GFXcanvas1& c, const uint8_t* text, int y0, int h) {
  static const int R = 4, SIDE[R + 1] = {4, 4, 3, 3, 1};   // how far the rim goes sideways, by rows up or down
  const int B = c.width() / 8;
  for (int y = y0; y < y0 + h; y++) {
    uint8_t* to = c.getBuffer() + y * B;
    for (int r = max(y - R, y0); r <= min(y + R, y0 + h - 1); r++) {
      const uint8_t* t = text + (r - y0) * B;
      const int side = SIDE[abs(r - y)];
      for (int i = 0; i < B; i++) {
        const uint32_t ink = (i ? (uint8_t)~t[i - 1] : 0) << 16 | (uint8_t)~t[i] << 8 | (i + 1 < B ? (uint8_t)~t[i + 1] : 0);
        if (ink) for (int s = -side; s <= side; s++) to[i] |= ink >> (8 + s);
      }
    }
    const uint8_t* own = text + (y - y0) * B;
    for (int i = 0; i < B; i++) to[i] &= own[i];
  }
}

// The same in a narrow column: words go on in the next line before `right`, a line break starts `gap` lower. What
// follows a | stands at x + column, its further lines too. Returns the last baseline.
int wrapKeys(GFXcanvas1& c, const String& s, int x, int y, int right, int column, int gap, uint16_t ink) {
  static const int LINE = 23;
  int left = x, at = x;
  c.setFont(&FreeSans9pt7b);
  for (int i = 0, n = s.length(); i < n;) {
    if (s[i] == '\n') { y += gap; at = left = x; i++; continue; }
    if (s[i] == '|') { left = x + column; at = max(at + 6, left); i++; continue; }
    if (s[i] == ' ') { at += 5; i++; continue; }
    const int close = s[i] == '[' ? s.indexOf(']', i) : -1;
    int end = close > 0 ? close + 1 : i + 1;
    if (close <= 0) while (end < n && s[end] != ' ' && s[end] != '\n' && s[end] != '|' && s[end] != '[') end++;
    const String word = close > 0 ? s.substring(i + 1, close) : s.substring(i, end);
    const int wide = symbolsWidth(c, word, 11) + (close > 0 ? 11 : 0);
    if (at + wide > right && at > left) { at = left; y += LINE; }
    if (close > 0) {
      const int to = printText(c, word, at + 6, y, 11, ink) + 5;
      c.drawRoundRect(at, y - 17, to - at, 23, 4, ink);
      at = to + 1;
    } else at = printText(c, word, at, y, 11, ink);
    i = end;
  }
  return y;
}

String cutTo(GFXcanvas1& c, String s, int room, int size) {
  if (symbolsWidth(c, s, size) <= room) return s;
  for (int at; (at = s.lastIndexOf(',')) > 0;) {   // whole parts first
    s = s.substring(0, at);
    if (symbolsWidth(c, s, size) <= room) return s;
  }
  while (s.length() && symbolsWidth(c, s, size) > room) {
    int n = s.length() - 1;
    while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80) n--;   // a symbol goes as a whole
    s.remove(n);
  }
  s.trim();
  return s;
}

}
