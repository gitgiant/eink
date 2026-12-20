// The CrowPanel 5.79's own wiring. Panel pins are from Elecrow's README.
#pragma once
namespace eink {
const int PIN_EPD_SCK = 12, PIN_EPD_MOSI = 11, PIN_EPD_RES = 47, PIN_EPD_DC = 46, PIN_EPD_CS = 45, PIN_EPD_BUSY = 48;
const int PIN_EPD_POWER = 7;   // high: the panel has power
// Keys, low when pressed. From Elecrow's tutorial; not yet confirmed on the board.
const int PIN_KEY_MENU = 2, PIN_KEY_BACK = 1, PIN_KEY_UP = 6, PIN_KEY_DOWN = 4, PIN_KEY_OK = 5;
}
