#include "keys.h"
#include "pins.h"

namespace eink {

static const char* const NAMES[] = {"none", "up", "down", "ok", "menu", "back"};
const char* keyName(Key k) { return NAMES[k]; }
Key keyByName(const char* name) {
  for (int i = 1; i <= 5; i++) if (!strcmp(name, NAMES[i])) return (Key)i;
  return KEY_NONE;
}

const uint32_t DEBOUNCE_MS = 25, HOLD_MS = 400, REPEAT_MS = 110;

void Keys::begin() {
  const int pins[] = {PIN_KEY_UP, PIN_KEY_DOWN, PIN_KEY_OK, PIN_KEY_MENU, PIN_KEY_BACK};
  const Key keys[] = {KEY_UP, KEY_DOWN, KEY_OK, KEY_MENU, KEY_BACK};
  for (int i = 0; i < 5; i++) {
    keys_[i] = {pins[i], keys[i], false, 0, 0, 0};
    pinMode(pins[i], INPUT_PULLUP);
  }
}

void Keys::inject(Key k) {
  if (k != KEY_NONE && queued_ < 8) queue_[queued_++] = k;
}

bool Keys::poll(KeyEvent& e) {
  if (queued_) {
    e = {queue_[0], 0};
    memmove(queue_, queue_ + 1, --queued_);
    return true;
  }
  uint32_t now = millis();
  const auto turned = [this](Key k) { return !flip_ ? k : k == KEY_UP ? KEY_DOWN : k == KEY_DOWN ? KEY_UP : k; };
  for (One& k : keys_) {
    bool down = digitalRead(k.pin) == LOW;
    if (down != k.down && now - k.changed >= DEBOUNCE_MS) {
      k.down = down;
      k.changed = now;
      k.repeat = 0;
      k.next = now + HOLD_MS;
      if (down) { e = {turned(k.key), 0}; return true; }
    } else if (k.down && (k.key == KEY_UP || k.key == KEY_DOWN) && (int32_t)(now - k.next) >= 0) {
      k.next = now + REPEAT_MS;
      e = {turned(k.key), ++k.repeat};
      return true;
    }
  }
  return false;
}

}
