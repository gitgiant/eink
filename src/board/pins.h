// The CrowPanel 5.79's own wiring. Panel pins are from Elecrow's README.
#pragma once
namespace eink {
const int PIN_EPD_SCK = 12, PIN_EPD_MOSI = 11, PIN_EPD_RES = 47, PIN_EPD_DC = 46, PIN_EPD_CS = 45, PIN_EPD_BUSY = 48;
const int PIN_EPD_POWER = 7;   // high: the panel has power
// Keys, low when pressed. As in Elecrow's schematic (V1.3: IO1_EXIT, IO2_MENU, IO6_UP, IO4_DOWN,
// IO5_CONF); not yet tried with a finger.
const int PIN_KEY_MENU = 2, PIN_KEY_BACK = 1, PIN_KEY_UP = 6, PIN_KEY_DOWN = 4, PIN_KEY_OK = 5;
// A host on a cable, at the 2x10 header: TX to its RX, RX to its TX, and ground. The header has
// GPIO 3, 9, 15, 17, 19, 21 and 38, 20, 18, 16, 14, 8, with four GND and four 3V3 pins.
const int PIN_HOST_TX = 17, PIN_HOST_RX = 18;
const uint32_t HOST_BAUD = 921600;
// The microSD slot, on its own SPI bus (pins from Elecrow's factory code). PIN_SD_POWER high
// powers the card: with it low no card answers (found on the board; Elecrow's code has it
// commented out).
const int PIN_SD_SCK = 39, PIN_SD_MISO = 13, PIN_SD_MOSI = 40, PIN_SD_CS = 10, PIN_SD_POWER = 42;
}
