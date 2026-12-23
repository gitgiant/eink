// A test for a 2.25" ST7789 colour strip (76 x 284) wired to the board's 2x10 header. The e-paper
// is not touched: it keeps its last picture. Flash apps/terminal afterwards to get the terminal back.
//
// Wires. The header is a right-angle socket opening at the top edge. Its solder pads, seen from the
// back with the USB-C at the bottom (from Elecrow's V1.3 board file), left to right:
//   pads nearer the edge:     3   9  15  17  19  21  GND GND GND GND
//   pads further from it:     8  14  16  18  20  38  3V3 3V3 3V3 3V3
// Which of the two is the socket's row next to the board is not checked, and a mix-up reverses the
// power: go by the print on the board, and find 3V3 and GND with a meter first.
// VCC and BLK to 3V3 (never 5V), GND to GND, RES 8, SCL 14, SDA 16, CS 9, DC 15.
// 17 and 18 stay free: they are the terminal's cable.
//
// Keys: the dial's turn picks the test, its press swaps red and blue, Menu steps the SPI clock,
// Back inverts the colours. The same from a computer at 115200 baud: n, p, c, s, i; r turns the
// picture round.
#include <eink.h>
#include <SPI.h>
#include <Adafruit_GFX.h>

using eink::Keys; using eink::KeyEvent;
using eink::KEY_UP; using eink::KEY_DOWN; using eink::KEY_OK; using eink::KEY_MENU; using eink::KEY_BACK;

const int PIN_RES = 8, PIN_SCL = 14, PIN_SDA = 16, PIN_CS = 9, PIN_DC = 15;
const int W = 284, H = 76;
// The glass sits in the middle of the controller's 320 x 240, so these hold both ways round.
const int X0 = 18, Y0 = 82;
const int MHZ[] = {10, 20, 27, 40, 80};
const char* const TESTS[] = {"card", "colours", "ramps", "motion", "white"};
const int N_TESTS = 5;

SPIClass spi(HSPI);
GFXcanvas16 c(W, H);
Keys keys;
int test = 0, clockAt = 2;
bool bgr = true, inverted = false, flipped = false;
float fps = 0;
uint32_t pushUs = 0;

void send(uint8_t cmd, const uint8_t* data = nullptr, int len = 0) {
  spi.beginTransaction(SPISettings(MHZ[clockAt] * 1000000, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_CS, LOW);
  digitalWrite(PIN_DC, LOW);
  spi.write(cmd);
  digitalWrite(PIN_DC, HIGH);
  if (len) spi.writeBytes(data, len);
  digitalWrite(PIN_CS, HIGH);
  spi.endTransaction();
}
void send1(uint8_t cmd, uint8_t v) { send(cmd, &v, 1); }

// Lying down: rows and columns swapped, one of them mirrored.
void orient() {
  send1(0x36, (flipped ? 0xA0 : 0x60) | (bgr ? 0x08 : 0));
  send(inverted ? 0x21 : 0x20);
}

void beginStrip() {
  pinMode(PIN_CS, OUTPUT);
  digitalWrite(PIN_CS, HIGH);
  pinMode(PIN_DC, OUTPUT);
  pinMode(PIN_RES, OUTPUT);
  spi.begin(PIN_SCL, -1, PIN_SDA, -1);
  digitalWrite(PIN_RES, HIGH); delay(10);
  digitalWrite(PIN_RES, LOW);  delay(20);
  digitalWrite(PIN_RES, HIGH); delay(150);
  send(0x01); delay(150);    // software reset
  send(0x11); delay(120);    // wake
  send1(0x3A, 0x55);         // 16 bits a pixel
  orient();
  send(0x13);
}

void push() {
  const uint32_t t = micros();
  const uint8_t cols[] = {X0 >> 8, X0 & 255, (X0 + W - 1) >> 8, (X0 + W - 1) & 255};
  const uint8_t rows[] = {Y0 >> 8, Y0 & 255, (Y0 + H - 1) >> 8, (Y0 + H - 1) & 255};
  send(0x2A, cols, 4);
  send(0x2B, rows, 4);
  spi.beginTransaction(SPISettings(MHZ[clockAt] * 1000000, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_CS, LOW);
  digitalWrite(PIN_DC, LOW);
  spi.write(0x2C);
  digitalWrite(PIN_DC, HIGH);
  spi.writePixels(c.getBuffer(), W * H * 2);
  digitalWrite(PIN_CS, HIGH);
  spi.endTransaction();
  pushUs = micros() - t;
}

const uint16_t RED = 0xF800, GREEN = 0x07E0, BLUE = 0x001F, WHITE16 = 0xFFFF, YELLOW = 0xFFE0;

void label(int x, int y, int size, uint16_t colour, const String& s) {
  c.setTextSize(size);
  c.setTextColor(colour);
  c.setCursor(x, y);
  c.print(s);
}

uint16_t rgb(int r, int g, int b) { return (r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3; }

// A one-pixel frame on the very edge: a side that is missing means a wrong offset.
void drawCard() {
  c.fillScreen(0);
  c.drawRect(0, 0, W, H, WHITE16);
  label(8, 8, 2, WHITE16, "ST7789 284 x 76");
  const uint16_t cs[] = {RED, GREEN, BLUE};
  const char* const names[] = {"RED", "GREEN", "BLUE"};
  for (int i = 0; i < 3; i++) {
    c.fillRect(8 + i * 62, 30, 56, 22, cs[i]);
    label(12 + i * 62, 37, 1, i == 1 ? 0 : WHITE16, names[i]);
  }
  c.fillTriangle(W - 40, 8, W - 8, 8, W - 8, 40, YELLOW);   // top right corner
  label(8, 60, 1, WHITE16, String(MHZ[clockAt]) + " MHz  " + (bgr ? "BGR" : "RGB") +
        (inverted ? "  inverted" : "  not inverted"));
}

void drawColours() {
  const uint16_t cs[] = {WHITE16, YELLOW, 0x07FF, GREEN, 0xF81F, RED, BLUE, 0};
  for (int x = 0; x < W; x++) c.drawFastVLine(x, 0, H, cs[x * 8 / W]);
}

void drawRamps() {
  for (int x = 0; x < W; x++) {
    const int v = x * 255 / (W - 1);
    c.drawFastVLine(x, 0, 19, rgb(v, 0, 0));
    c.drawFastVLine(x, 19, 19, rgb(0, v, 0));
    c.drawFastVLine(x, 38, 19, rgb(0, 0, v));
    c.drawFastVLine(x, 57, 19, rgb(v, v, v));
  }
}

// A moving wave and bar, for smoothness and tearing.
void drawMotion() {
  c.fillScreen(0);
  const float t = millis() / 1000.0f;
  int last = 0;
  for (int x = 0; x < W; x++) {
    const int y = H / 2 + sinf(x * 0.045f + t * 5) * 22 * sinf(x * 0.011f + t);
    if (x) c.drawLine(x - 1, last, x, y, rgb(40 + x * 200 / W, 220 - x * 160 / W, 255));
    last = y;
  }
  c.fillRect((millis() / 5) % (W - 6), 0, 6, H, YELLOW);
  label(4, 4, 1, WHITE16, String(fps, 0) + " fps  " + MHZ[clockAt] + " MHz  " + String(pushUs / 1000.0f, 1) + " ms");
}

void draw() {
  switch (test) {
    case 0: drawCard(); break;
    case 1: drawColours(); break;
    case 2: drawRamps(); break;
    case 3: drawMotion(); break;
    case 4: c.fillScreen(WHITE16); break;
  }
  push();
}

void act(char k) {
  if (k == 'n') test = (test + 1) % N_TESTS;
  else if (k == 'p') test = (test + N_TESTS - 1) % N_TESTS;
  else if (k == 's') clockAt = (clockAt + 1) % 5;
  else if (k == 'c') bgr = !bgr;
  else if (k == 'i') inverted = !inverted;
  else if (k == 'r') flipped = !flipped;
  else return;
  orient();
  draw();
  Serial.printf("%s, %d MHz, %s, inverted %d, turned %d, %.1f ms a frame\n", TESTS[test],
                MHZ[clockAt], bgr ? "BGR" : "RGB", inverted, flipped, pushUs / 1000.0f);
}

void setup() {
  Serial.begin(115200);
  keys.begin();
  beginStrip();
  draw();          // before the display is on, so no noise shows
  send(0x29);
  Serial.println("strip test: n/p test, s clock, c red/blue, i invert, r turn");
}

void loop() {
  KeyEvent e;
  while (keys.poll(e)) {
    if (e.key == KEY_UP) act('p');
    if (e.key == KEY_DOWN) act('n');
    if (e.key == KEY_OK) act('c');
    if (e.key == KEY_MENU) act('s');
    if (e.key == KEY_BACK) act('i');
  }
  while (Serial.available()) act(Serial.read());
  if (test == 3) {
    static uint32_t from = 0;
    static int frames = 0;
    draw();
    frames++;
    if (millis() - from >= 1000) {
      fps = frames * 1000.0f / (millis() - from);
      from = millis();
      frames = 0;
    }
  }
  delay(1);
}
