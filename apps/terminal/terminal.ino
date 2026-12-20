// The terminal: shows whatever menus a host describes over a serial link and reports what the
// dial and buttons do. See src/ui/ui.h for the messages. Two links: the USB port (230400 baud),
// and a cable at the header (PIN_HOST_TX, PIN_HOST_RX, 921600 baud). It talks on the one a host
// answers on.
#include <eink.h>
#include <driver/gpio.h>

using namespace eink;

Panel panel;
Keys keys;
Link usb, cable;
Ui ui;

void onUsb(uint8_t channel, const uint8_t* data, int len) {
  if (channel != CH_UI) return;
  ui.heardOn(usb);
  ui.onMessage(data, len);
}

void onCable(uint8_t channel, const uint8_t* data, int len) {
  if (channel != CH_UI) return;
  ui.heardOn(cable);
  ui.onMessage(data, len);
}

// Runs in the main loop and all through a panel refresh, so a turn of the dial reaches the host
// at once even while the panel is busy.
void pump() {
  usb.poll();
  cable.poll();
  KeyEvent e;
  while (keys.poll(e)) ui.onKey(e);
}

void setup() {
  Serial.setRxBufferSize(16384);
  Serial.begin(230400);
  Serial1.setRxBufferSize(16384);
  Serial1.begin(HOST_BAUD, SERIAL_8N1, PIN_HOST_RX, PIN_HOST_TX);
  gpio_pullup_en((gpio_num_t)PIN_HOST_RX);   // quiet with no cable in
  keys.begin();
  usb.begin(Serial, onUsb);
  cable.begin(Serial1, onCable);
  ui.begin(panel, usb, keys, &cable);
  panel.begin(pump);
}

void loop() {
  pump();
  ui.tick();
  delay(2);
}
