// The board's dial (up, down, press) and its Menu and Back buttons, with debounce and repeat.
#pragma once
#include <Arduino.h>

namespace eink {

enum Key : uint8_t { KEY_NONE, KEY_UP, KEY_DOWN, KEY_OK, KEY_MENU, KEY_BACK };
const char* keyName(Key k);
Key keyByName(const char* name);

struct KeyEvent {
  Key key = KEY_NONE;
  int repeat = 0;   // 0 for the press itself, then 1, 2, ... while up or down is held
};

class Keys {
 public:
  void begin();
  bool poll(KeyEvent& e);   // true when there is an event; call often
  void inject(Key k);       // a key press from the host (for tests)

 private:
  struct One { int pin; Key key; bool down; uint32_t changed, next; int repeat; };
  One keys_[5];
  Key queue_[8];
  int queued_ = 0;
};

}
