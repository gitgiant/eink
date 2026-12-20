// The terminal: shows whatever menus a host describes over the serial link (the USB port, 230400
// baud) and reports what the dial and buttons do. See src/ui/ui.h for the messages.
#include <eink.h>

using namespace eink;

Panel panel;
Keys keys;
Link wire;
Ui ui;

void onFrame(uint8_t channel, const uint8_t* data, int len) {
  if (channel == CH_UI) ui.onMessage(data, len);
}

// Runs in the main loop and all through a panel refresh, so a turn of the dial reaches the host
// at once even while the panel is busy.
void pump() {
  wire.poll();
  KeyEvent e;
  while (keys.poll(e)) ui.onKey(e);
}

void setup() {
  Serial.setRxBufferSize(16384);
  Serial.begin(230400);
  keys.begin();
  wire.begin(Serial, onFrame);
  ui.begin(panel, wire, keys);
  panel.begin(pump);
}

void loop() {
  pump();
  ui.tick();
  delay(2);
}
