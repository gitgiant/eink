#include "ui.h"
#include <ArduinoJson.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSans12pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>

namespace eink {

const int BAR_H = 34, ROW_H = 34, HINT_H = ROW_H;
const int FOOT_H = 34;                 // with tabs: the bar at the foot
const char HINTS[] = "mlge";           // what is open: a menu, a list, a grid, a value being turned
const int FULL_AFTER = 30;            // partial updates before a full refresh is due
const uint32_t FULL_IDLE_MS = 4000;   // and only once the user has been still this long
const int TIDY_AFTER = 5;             // with nobody there and nothing moving, after fewer
const uint32_t TIDY_IDLE_MS = 90000, TIDY_STILL_MS = 20000;
// With trails the ghosts of old pictures are wanted. But the panel's maker asks for a full refresh every 5 partial
// updates, and warns of ghosts that stay for good, so there is still an end to it.
const int TRAILS_FULL_AFTER = 200;
const uint32_t TRAILS_FULL_MS = 3600000;
// A picture that moves has the panel refresh all the time. A pause after each refresh lets a key be seen sooner, and
// the full refresh waits until the picture rests, though not for ever.
const uint32_t PICTURE_PAUSE_MS = 200, PICTURE_REST_MS = 4000;
const int PICTURE_FULL_AFTER = 400;
static const GFXfont* const FONTS[] = {&FreeSans9pt7b, &FreeSansBold12pt7b, &FreeSansBold18pt7b, &FreeSansBold24pt7b};

void Ui::begin(Panel& panel, Link& link, Keys& keys, Link* second) {
  panel_ = &panel; link_ = &link; keys_ = &keys; other_ = second;
}

void Ui::heardOn(Link& link) {
  if (&link == link_) return;
  other_ = link_;
  link_ = &link;
}

int Ui::find(int id) const {
  for (size_t i = 0; i < nodes_.size(); i++) if (nodes_[i].id == id) return i;
  return -1;
}

static void sendJson(Link* link, JsonDocument& d) {
  String s;
  serializeJson(d, s);
  link->send(CH_UI, s);
}

// ---- messages from the host ----

void Ui::onMessage(const uint8_t* data, int len) {
  JsonDocument d;
  if (deserializeJson(d, data, len)) return;
  const char* t = d["t"] | "";
  if (!strcmp(t, "reset")) {
    nodes_.clear();
    for (String& h : hints_) h = "";
    tabs_.clear(); rowKeys_.clear();
    barLeft_ = "";
    ready_ = editing_ = false;
    cur_ = home_ = menu_ = -1;
    dirty_ = true;
  } else if (!strcmp(t, "n")) {
    Node n;
    n.id = d["id"] | 0;
    n.kind = (d["k"] | "m")[0];
    n.name = d["n"] | "";
    n.text = d["x"] | "";
    n.max = d["max"] | 1;
    n.value = d["v"] | 0;
    n.px = d["px"] | 0; n.py = d["py"] | 0; n.font = constrain(d["f"] | 1, 0, 3);
    n.dial = d["dial"] | -1; n.ok = d["ok"] | -1;
    n.keys = (d["keys"] | 0) != 0;
    n.stay = (d["stay"] | 0) != 0;
    n.cols = max(1, d["cols"] | 3);
    int parent = d["p"].is<int>() ? find(d["p"]) : -1;
    n.parent = parent;
    nodes_.push_back(n);
    if (parent >= 0) nodes_[parent].kids.push_back(nodes_.size() - 1);
  } else if (!strcmp(t, "ready")) {
    home_ = find(d["home"] | -1);
    menu_ = find(d["menu"] | -1);
    cur_ = home_ >= 0 ? home_ : menu_;
    ready_ = cur_ >= 0;
    dirty_ = true;
  } else if (!strcmp(t, "v")) {
    int i = find(d["id"] | -1);
    if (i < 0) return;
    if (d["max"].is<int>()) set(nodes_[i].max, max(0, d["max"].as<int>()));
    if (d["v"].is<int>()) set(nodes_[i].value, d["v"].as<int>());
    if (d["x"].is<const char*>()) set(nodes_[i].text, String(d["x"].as<const char*>()));
    if (d["n"].is<const char*>()) set(nodes_[i].name, String(d["n"].as<const char*>()));
  } else if (!strcmp(t, "vs")) {
    for (JsonArray one : d["s"].as<JsonArray>()) {
      int i = find(one[0] | -1);
      if (i < 0) continue;
      if (one[1].is<int>()) set(nodes_[i].value, one[1].as<int>());
      if (one[2].is<const char*>()) set(nodes_[i].text, String(one[2].as<const char*>()));
    }
  } else if (!strcmp(t, "l")) {
    int i = find(d["id"] | -1);
    if (i < 0) return;
    Node& n = nodes_[i];
    const bool add = (d["add"] | 0) != 0;
    if (!add) n.items.clear();
    for (JsonVariant item : d["i"].as<JsonArray>()) n.items.push_back(item.as<const char*>());
    if (!add || d["sel"].is<int>()) n.sel = d["sel"] | -1;
    if (d["cur"].is<int>()) n.cursor = d["cur"];
    if ((d["more"] | 0) != 0) return;   // the cursor is kept in range once the last part is in
    if (n.cursor < 0 || n.cursor >= (int)n.items.size()) n.cursor = 0;
    if (n.top >= (int)n.items.size()) n.top = n.cursor;
    keepInView(n);
    dirty_ = true;
  } else if (!strcmp(t, "rows")) {
    const int i = find(d["id"] | -1);
    if (i < 0) return;
    Node& n = nodes_[i];
    const int on = n.cursor < (int)n.kids.size() ? n.kids[n.cursor] : -1;
    n.kids.clear();
    for (JsonVariant id : d["ids"].as<JsonArray>()) { const int k = find(id | -1); if (k >= 0 && nodes_[k].parent == i) n.kids.push_back(k); }
    int at = -1;
    for (size_t k = 0; k < n.kids.size(); k++) if (n.kids[k] == on) at = k;
    if (at < 0 && i == cur_) setEditing(false);
    if (at < 0) n.top = 0;
    n.cursor = max(at, 0);
    n.top = min(n.top, max(0, (int)n.kids.size() - rows(n)));
    keepInView(n);
    if (i == cur_) sayCursor();
    dirty_ = true;
  } else if (!strcmp(t, "go")) {
    int i = find(d["id"] | -1);
    if (i < 0 || !ready_) return;
    open(i);
    dirty_ = true;
  } else if (!strcmp(t, "page")) {
    int i = find(d["id"] | -1);
    if (i < 0) return;
    nodes_[i].dial = d["dial"] | -1;
    nodes_[i].ok = d["ok"] | -1;
    nodes_[i].full = d["full"] | 0;
  } else if (!strcmp(t, "pic")) {
    const int i = find(d["id"] | -1);
    if (i < 0) return;
    const int y = constrain(d["y"] | 0, 0, H);
    set(nodes_[i].picY, y);
    set(nodes_[i].picH, (int)constrain(d["h"] | 0, 0, H - y));
    set(nodes_[i].pic, (int)constrain(d["n"] | 0, 0, PICTURES - 1));
  } else if (!strcmp(t, "bar")) {
    const bool was = dirty_;
    set(bar_, String(d["x"] | ""));
    set(barLeft_, String(d["l"] | ""));
    if (cur_ >= 0 && nodes_[cur_].full) dirty_ = was;   // not seen there
  } else if (!strcmp(t, "tabs")) {
    tabs_.clear(); rowKeys_.clear();
    for (JsonVariant id : d["ids"].as<JsonArray>()) { const int i = find(id | -1); if (i >= 0) tabs_.push_back(i); }
    for (JsonVariant k : d["keys"].as<JsonArray>()) rowKeys_.push_back(k | "");
    dirty_ = true;
  } else if (!strcmp(t, "tab")) {
    openTab(d["i"] | -1);
  } else if (!strcmp(t, "pick")) {
    pick(d["i"] | -1);
  } else if (!strcmp(t, "d")) {   // kept as it came, read when it is drawn
    const int i = find(d["id"] | -1);
    if (i < 0) return;
    nodes_[i].value = d["deep"] | 0;
    String s;
    s.reserve(len);
    for (int k = 0; k < len; k++) s += (char)data[k];
    if (nodes_[i].text == s) return;
    nodes_[i].text = s;
    if (i == cur_) dirty_ = true;
  } else if (!strcmp(t, "hint")) {
    const char* k = d["k"] | "";
    const char* at = *k ? strchr(HINTS, *k) : nullptr;
    if (at) set(hints_[at - HINTS], String(d["x"] | ""));
  } else if (!strcmp(t, "key")) {
    keys_->inject(keyByName(d["k"] | ""));
  } else if (!strcmp(t, "shot")) {
    shot_ = true;
  }
}

// ---- keys ----

void Ui::open(int index) {
  if (index < 0) return;
  cur_ = index;
  setEditing(false);
  Node& n = nodes_[cur_];
  if (n.kind == 'l' && n.sel >= 0) n.cursor = n.sel;
  keepInView(n);
  JsonDocument d;
  d["t"] = "open"; d["id"] = n.id;
  sendJson(link_, d);
  sayCursor();
}

void Ui::setEditing(bool on) {
  if (on == editing_) return;
  editing_ = on;
  JsonDocument d;
  d["t"] = "edit"; d["on"] = on ? 1 : 0;
  sendJson(link_, d);
}

// Where the cursor is, for a host that acts on "this one" (a menu's row).
void Ui::sayCursor() {
  if (cur_ < 0) return;
  Node& n = nodes_[cur_];
  if (n.kind != 'm' || n.cursor >= (int)n.kids.size()) return;
  JsonDocument d;
  d["t"] = "at"; d["id"] = nodes_[n.kids[n.cursor]].id;
  sendJson(link_, d);
}

// Turns a value by one click, or by more the longer the dial is held.
void Ui::change(Node& n, int by, int repeat) {
  int step = repeat < 6 ? 1 : repeat < 16 ? max(1, n.max / 50) : max(1, n.max / 20);
  int v = constrain(n.value + by * step, 0, n.max);
  if (v == n.value) return;
  n.value = v;
  JsonDocument d;
  d["t"] = "v"; d["id"] = n.id; d["v"] = v;
  sendJson(link_, d);   // the host acts on it now; the panel follows when it can
}

void Ui::activate(int index) {
  Node& n = nodes_[index];
  if (n.kind == 'm' || n.kind == 'p' || n.kind == 'l' || n.kind == 'g' || n.kind == 'd') open(index);
  else if (n.kind == 'v') setEditing(true);
  else if (n.kind == 'a') {
    JsonDocument d;
    d["t"] = "a"; d["id"] = n.id;
    sendJson(link_, d);
  }
}

int Ui::tabOf(int index) const {
  for (int at = index; at >= 0; at = nodes_[at].parent)
    for (size_t i = 0; i < tabs_.size(); i++) if (tabs_[i] == at) return i;
  return -1;
}

void Ui::openTab(int i) {
  if (!ready_ || i < 0 || i >= (int)tabs_.size()) return;
  lastActivity_ = millis();
  dirty_ = true;
  if (tabOf(cur_) != i) open(tabs_[i]);
  else if (nodes_[cur_].kind == 'd' && nodes_[cur_].value) deskKey("back");
  else open(nodes_[cur_].parent >= 0 ? nodes_[cur_].parent : home_ >= 0 ? home_ : cur_);
}

void Ui::pick(int i) {
  if (!ready_ || cur_ < 0 || i < 0) return;
  Node& n = nodes_[cur_];
  if (n.kind == 'd') { lastActivity_ = millis(); deskKey("pick", i); return; }
  const int count = n.kind == 'l' ? n.items.size() : n.kind == 'm' ? n.kids.size() : 0, at = n.top + i;
  if (i >= rows(n) || at >= count) return;
  if (editing_ && at == n.cursor) { onKey({KEY_OK, 0}); return; }
  if (at != n.cursor) { setEditing(false); n.cursor = at; sayCursor(); }
  onKey({KEY_OK, 0});
}

void Ui::deskKey(const char* key, int i) {
  JsonDocument d;
  d["t"] = "d"; d["id"] = nodes_[cur_].id; d["k"] = key; d["i"] = i;
  sendJson(link_, d);
}

void Ui::onKey(const KeyEvent& e) {
  JsonDocument d;
  d["t"] = "key"; d["k"] = keyName(e.key); d["r"] = e.repeat;
  sendJson(link_, d);
  lastActivity_ = millis();
  if (!ready_ || cur_ < 0) return;
  dirty_ = true;
  Node& n = nodes_[cur_];
  if (e.key == KEY_MENU) { open(n.kind == 'p' || n.kind == 'g' ? menu_ : home_ >= 0 ? home_ : menu_); return; }

  if (n.kind == 'd') {
    if (e.key == KEY_BACK && !n.value) open(n.parent >= 0 ? n.parent : home_ >= 0 ? home_ : cur_);
    else deskKey(keyName(e.key));
    dirty_ = nodes_[cur_].kind != 'd';   // a desk is drawn again when the host has answered
    return;
  }

  if (n.kind == 'g') {
    const int count = n.kids.size();
    if (!count) { if (e.key == KEY_BACK) open(n.parent >= 0 ? n.parent : home_); return; }
    const int sel = constrain(n.value, 0, count - 1);
    if (e.key == KEY_UP) change(nodes_[n.kids[sel]], 1, e.repeat);
    else if (e.key == KEY_DOWN) change(nodes_[n.kids[sel]], -1, e.repeat);
    else if (e.key == KEY_OK) {
      n.value = (sel + 1) % count;
      JsonDocument v;
      v["t"] = "v"; v["id"] = n.id; v["v"] = n.value;
      sendJson(link_, v);
    } else if (e.key == KEY_BACK) open(n.parent >= 0 ? n.parent : home_ >= 0 ? home_ : menu_);
    return;
  }

  if (n.kind == 'p') {
    int dial = find(n.dial), ok = find(n.ok);
    if (e.key == KEY_UP && dial >= 0) change(nodes_[dial], 1, e.repeat);
    else if (e.key == KEY_DOWN && dial >= 0) change(nodes_[dial], -1, e.repeat);
    else if (e.key == KEY_OK && ok >= 0) activate(ok);
    return;
  }

  int count = n.kind == 'l' ? n.items.size() : n.kids.size();
  if (editing_ && n.kind == 'm' && n.cursor < count) {
    Node& v = nodes_[n.kids[n.cursor]];
    if (e.key == KEY_UP) change(v, 1, e.repeat);
    else if (e.key == KEY_DOWN) change(v, -1, e.repeat);
    else setEditing(false);   // press or Back: done
    return;
  }
  const int was = n.cursor;
  if (e.key == KEY_UP && n.cursor > 0) n.cursor--;
  else if (e.key == KEY_DOWN && n.cursor < count - 1) n.cursor++;
  else if (e.key == KEY_BACK) open(n.parent >= 0 ? n.parent : home_ >= 0 ? home_ : cur_);
  else if (e.key == KEY_OK && n.cursor < count) {
    if (n.kind == 'l') {
      if (!n.stay) n.sel = n.cursor;   // a browser's pick is not a setting
      JsonDocument p;
      p["t"] = "p"; p["id"] = n.id; p["i"] = n.cursor;
      sendJson(link_, p);
      if (!n.stay && n.parent >= 0) open(n.parent);
    } else activate(n.kids[n.cursor]);
  }
  keepInView(n);
  if (n.cursor != was && &n == &nodes_[cur_]) sayCursor();
}

const String& Ui::hint() const {
  static const String none;
  if (cur_ < 0) return none;
  const char* at = strchr(HINTS, editing_ ? 'e' : nodes_[cur_].kind);
  return at ? hints_[at - HINTS] : none;
}

// The same with and without editing, so that the rows stay where they are.
int Ui::rows(const Node& n) const {
  if (rowKeys_.size()) return rowKeys_.size();
  const char* at = strchr(HINTS, n.kind);
  return (H - BAR_H - (at && hints_[at - HINTS].length() ? HINT_H : 0)) / ROW_H;
}

int Ui::rowHeight(const Node& n) const { return tabs_.size() ? (H - FOOT_H - BAR_H) / rows(n) : ROW_H; }

void Ui::keepInView(Node& n) {
  if (n.cursor < n.top) n.top = n.cursor;
  if (n.cursor >= n.top + rows(n)) n.top = n.cursor - rows(n) + 1;
}

// ---- drawing ----

static const uint8_t DOTS[8][8] = {   // ordered dither (Bayer)
    {0, 32, 8, 40, 2, 34, 10, 42},  {48, 16, 56, 24, 50, 18, 58, 26}, {12, 44, 4, 36, 14, 46, 6, 38},
    {60, 28, 52, 20, 62, 30, 54, 22}, {3, 35, 11, 43, 1, 33, 9, 41},  {51, 19, 59, 27, 49, 17, 57, 25},
    {15, 47, 7, 39, 13, 45, 5, 37}, {63, 31, 55, 23, 61, 29, 53, 21}};

// What is picked: grey dots behind what stands there already, from `from` 64ths of ink at the left to `to` at the right,
// with a clear rim of 3 pixels around everything drawn.
static void glow(GFXcanvas1& c, int x, int y, int w, int h, int from, int to) {
  const int B = W / 8, x1 = min(x + w, W), y1 = min(y + h, H);
  static uint8_t rows[7][W / 8];   // the rows as they were, three above to three below
  auto load = [&](int r) { if (r >= y && r < y1) memcpy(rows[r % 7], c.getBuffer() + r * B, B); };
  for (int r = y; r < y + 3; r++) load(r);
  for (int j = y; j < y1; j++) {
    load(j + 3);
    uint8_t paper[W / 8];   // a bit is off where one of the seven rows has ink
    memset(paper, 0xFF, B);
    for (int r = max(j - 3, y); r <= min(j + 3, y1 - 1); r++)
      for (int k = x >> 3; k <= (x1 - 1) >> 3; k++) paper[k] &= rows[r % 7][k];
    uint8_t* line = c.getBuffer() + j * B;
    int ink = x - 9;        // the last column with ink, up to 3 to the right
    for (int i = x - 3; i < x1; i++) {
      const int k = i + 3;
      if (k < x1 && !(paper[k >> 3] & 0x80 >> (k & 7))) ink = k;
      if (i >= x && ink < i - 3 && from + (to - from) * (i - x) / w > DOTS[j & 7][i & 7]) line[i >> 3] &= ~(0x80 >> (i & 7));
    }
  }
}

static int textWidth(GFXcanvas1& c, const String& s) {
  int16_t x, y; uint16_t w, h;
  c.getTextBounds(s, 0, 0, &x, &y, &w, &h);
  return w + x;
}
static const char* const SYMBOLS[] = {"○", "△", "□", "✕"};
// The same for text that may hold symbols, `size` high.
static int symbolsWidth(GFXcanvas1& c, String s, int size) {
  int symbols = 0;
  for (const char* one : SYMBOLS) for (int at; (at = s.indexOf(one)) >= 0; symbols++) s = s.substring(0, at) + s.substring(at + 3);
  return textWidth(c, s) + symbols * (size + 4);
}

// The symbols the fonts do not have, `size` high, standing on the baseline y. Returns the width.
static int symbol(GFXcanvas1& c, int which, int x, int y, int size, uint16_t ink) {
  const int r = size / 2, top = y - size, right = x + size;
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
static int printText(GFXcanvas1& c, const String& s, int x, int y, int size, uint16_t ink) {
  c.setCursor(x, y);
  for (const char* p = s.c_str(); *p;) {
    int which = -1;
    if ((uint8_t)*p >= 0x80)
      for (int i = 0; i < 4; i++) if (!strncmp(p, SYMBOLS[i], 3)) which = i;
    if (which < 0) { c.print(*p++); continue; }
    c.setCursor(c.getCursorX() + 1 + symbol(c, which, c.getCursorX() + 1, y, size, ink) + 2, y);
    p += 3;
  }
  return c.getCursorX();
}

// Text about buttons: [x] as a key cap, | goes on at x + column.
static void printKeys(GFXcanvas1& c, const String& s, int x, int y, int column, uint16_t ink) {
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

void Ui::row(const Node& n, int i, const String& name, const String& value, int bar, bool cursor, bool inverted, bool keys) {
  GFXcanvas1& c = panel_->canvas;
  const int h = rowHeight(n), y = BAR_H + i * h, w = W - 12, base = y + (h - ROW_H) / 2;   // base: as if it were ROW_H high
  const uint16_t ink = BLACK;
  c.setTextColor(ink);
  c.setFont(&FreeSansBold12pt7b);
  const bool cap = i < (int)rowKeys_.size() && !keys;   // a row that only explains keys has nothing to pick
  if (cap) { printKeys(c, "[" + rowKeys_[i] + "]", 18, base + 23, 0, ink); c.setFont(&FreeSansBold12pt7b); }
  if (keys) printKeys(c, name, 18, base + 23, 190, ink);
  else printText(c, name, cap ? 70 : 18, base + 24, 16, ink);
  c.setFont(&FreeSans12pt7b);
  c.setCursor(w - 14 - textWidth(c, value), base + 24);
  c.print(value);
  if (bar >= 0) {   // 0..1000: how far along its range a value is
    const int bx = 400, bw = 150, by = base + 12, bh = 10;
    c.drawRect(bx, by, bw, bh, ink);
    c.fillRect(bx, by, (long)bw * bar / 1000, bh, ink);
  }
  if (inverted) { c.drawRect(0, y, w, h, BLACK); c.drawRect(1, y + 1, w - 2, h - 2, BLACK); glow(c, 2, y + 2, w - 4, h - 4, 32, 10); }
  else if (cursor) { c.fillRect(0, y, 8, h, BLACK); glow(c, 8, y, w - 8, h, 26, 0); }
}

// The tabs along the top, the open one grey and with the name of the menu open below it, and the bar at the foot.
// A bar across the screen that fades in dots from black (left of x0) to white (right of x1), a line on top.
static void shade(GFXcanvas1& c, int y, int h, int x0, int x1) {
  if (x1 <= x0) x1 = x0 + 1;
  c.fillRect(0, y, x0, h, BLACK);
  c.fillRect(x1, y, W - x1, h, WHITE);
  for (int j = 0; j < h; j++)
    for (int x = x0; x < x1; x++) c.drawPixel(x, y + j, (x - x0) * 64 / (x1 - x0) > DOTS[j & 7][x & 7] ? WHITE : BLACK);
  c.drawFastHLine(0, y, W, BLACK);
}

void Ui::renderTabs() {
  GFXcanvas1& c = panel_->canvas;
  const int on = tabOf(cur_), w = W / tabs_.size();
  for (int i = 0; i < (int)tabs_.size(); i++) {
    if (i) c.drawFastVLine(i * w, 0, BAR_H, BLACK);
    const uint16_t ink = BLACK;
    const String& tab = nodes_[tabs_[i]].name;
    c.setTextColor(ink);
    c.setFont(&FreeSansBold12pt7b);
    if (i != on || cur_ == tabs_[i]) { printText(c, tab, i * w + 14, 24, 16, ink); continue; }
    // The tab's symbol stays, if its name starts with one; the menu's name takes the largest type that fits.
    int x = i * w + 14;
    if (tab.length() && (uint8_t)tab[0] >= 0x80) x = printText(c, tab.substring(0, tab.indexOf(' ') + 1), x, 24, 16, ink);
    const int room = (i + 1) * w - 6 - x;
    String name = nodes_[cur_].name;
    for (const GFXfont* f : {&FreeSansBold12pt7b, &FreeSansBold9pt7b, &FreeSans9pt7b}) {
      c.setFont(f);
      if (textWidth(c, name) <= room) break;
    }
    while (name.length() && textWidth(c, name) > room) name.remove(name.length() - 1);
    printText(c, name, x, 24, 16, ink);
  }
  c.drawFastHLine(0, BAR_H - 1, W, BLACK);
  if (on >= 0) { glow(c, on * w + 1, 0, w - 1, BAR_H - 1, 32, 8); c.fillRect(on * w, BAR_H - 3, w, 3, BLACK); }
  c.setFont(&FreeSans12pt7b);
  const int right = W - 12 - textWidth(c, bar_);
  c.setFont(&FreeSansBold12pt7b);
  String left = barLeft_;
  while (left.length() && 12 + symbolsWidth(c, left, 16) > right - 16) left.remove(left.length() - 1);
  shade(c, H - FOOT_H, FOOT_H, 12 + symbolsWidth(c, left, 16) + 14, right - 14);
  c.setTextColor(WHITE);
  printText(c, left, 12, H - 10, 16, WHITE);
  c.setFont(&FreeSans12pt7b);
  c.setTextColor(BLACK);
  c.setCursor(right, H - 10);
  c.print(bar_);
}

void Ui::renderTitle(Node& n) {
  GFXcanvas1& c = panel_->canvas;
  if (tabs_.size()) return;   // renderTabs() says it
  c.fillRect(0, 0, W, BAR_H, BLACK);
  c.setTextColor(WHITE);
  c.setFont(&FreeSansBold12pt7b);
  String title = n.name;
  for (int p = n.parent; p >= 0 && nodes_[p].kind == 'm' && nodes_[p].parent >= 0; p = nodes_[p].parent)
    title = nodes_[p].name + " / " + title;
  c.setCursor(12, 24);
  c.print(title);
  c.setFont(&FreeSans12pt7b);
  c.setCursor(W - 12 - textWidth(c, bar_), 24);
  c.print(bar_);
}

void Ui::renderMenu(Node& n) {
  GFXcanvas1& c = panel_->canvas;
  renderTitle(n);
  const int count = n.kind == 'l' ? n.items.size() : n.kids.size(), ROWS = rows(n);
  for (int i = 0; i < ROWS && n.top + i < count; i++) {
    int k = n.top + i;
    bool cursor = k == n.cursor;
    if (n.kind == 'l') { row(n, i, n.items[k], k == n.sel ? "current" : "", -1, cursor, false, n.keys); continue; }
    Node& kid = nodes_[n.kids[k]];
    String value = kid.text;
    int bar = -1;
    if (kid.kind == 'm' || kid.kind == 'p' || kid.kind == 'g') value = kid.text.length() ? kid.text + "  >" : String(">");
    else if (kid.kind == 'l') value = kid.sel >= 0 && kid.sel < (int)kid.items.size() ? kid.items[kid.sel] : String(">");
    else if (kid.kind == 'v' && kid.max > 1) bar = 1000L * kid.value / kid.max;
    row(n, i, kid.name, value, bar, cursor, cursor && editing_);
  }
  if (count > ROWS) {   // where the window is in the list
    int y0 = BAR_H, track = ROWS * rowHeight(n), th = max(12, track * ROWS / count), ty = y0 + (long)(track - th) * n.top / (count - ROWS);
    c.drawFastVLine(W - 5, y0, track, BLACK);
    c.fillRect(W - 8, ty, 7, th, BLACK);
  }
  if (!count) { c.setTextColor(BLACK); c.setFont(&FreeSans12pt7b); c.setCursor(18, BAR_H + 24); c.print("(empty)"); }
}

// Cells of name, text and bar; the selected one grey.
void Ui::renderGrid(Node& n) {
  GFXcanvas1& c = panel_->canvas;
  renderTitle(n);
  const int count = n.kids.size(), cols = n.cols, rows = max(1, (count + cols - 1) / cols);
  const int cw = W / cols, ch = (H - BAR_H - (hint().length() ? HINT_H : 0)) / rows;
  for (int k = 0; k < count; k++) {
    Node& kid = nodes_[n.kids[k]];
    const int x = (k % cols) * cw, y = BAR_H + (k / cols) * ch;
    const bool sel = k == n.value;
    const uint16_t ink = BLACK;
    c.drawRect(x + 2, y + 2, cw - 4, ch - 4, BLACK);
    c.setTextColor(ink);
    c.setFont(&FreeSans9pt7b);
    c.setCursor(x + 10, y + 20);
    c.print(kid.name);
    c.setFont(&FreeSansBold12pt7b);
    c.setCursor(x + 10, y + ch - 24);
    c.print(kid.text);
    if (kid.kind == 'v' && kid.max > 0) {
      const int bx = x + 10, bw = cw - 20, by = y + ch - 16, bh = 7;
      c.drawRect(bx, by, bw, bh, ink);
      c.fillRect(bx, by, (long)bw * constrain(kid.value, 0, kid.max) / kid.max, bh, ink);
    }
    if (sel) glow(c, x + 3, y + 3, cw - 6, ch - 6, 32, 10);
  }
  if (!count) { c.setTextColor(BLACK); c.setFont(&FreeSansBold12pt7b); c.setCursor(18, BAR_H + 24); c.print("(empty)"); }
}

void Ui::renderDesk(Node& n) {
  GFXcanvas1& c = panel_->canvas;
  if (n.picH) { if (Picture* p = pictures_[n.pic]) p->draw(c, n.picY, n.picH); return; }
  JsonDocument d;
  if (deserializeJson(d, n.text)) return;
  const int top = BAR_H, high = H - FOOT_H - BAR_H;
  auto small = [&](const String& s, int x, int y, uint16_t ink) { c.setTextColor(ink); c.setFont(&FreeSans9pt7b); return printText(c, s, x, y, 12, ink); };
  auto smallRight = [&](const String& s, int x, int y, uint16_t ink) { c.setFont(&FreeSans9pt7b); small(s, x - textWidth(c, s), y, ink); };
  auto bold = [&](const String& s, int x, int y, uint16_t ink) { c.setTextColor(ink); c.setFont(&FreeSansBold12pt7b); printText(c, s, x, y, 16, ink); };
  auto cut = [&](String s, int room) { c.setFont(&FreeSans9pt7b); while (s.length() && textWidth(c, s) > room) s.remove(s.length() - 1); return s; };

  // The row keys.
  const int KW = 158, kh = high / 4;
  int i = 0;
  for (JsonArray k : d["k"].as<JsonArray>()) {
    const String name = k[0] | "", text = k[1] | "";
    const bool on = (k[2] | 0) != 0;
    const int y = top + i * kh;
    const uint16_t ink = BLACK;
    if (i) c.drawFastHLine(0, y, KW, BLACK);
    if (name.length() && i < (int)rowKeys_.size()) {
      c.setTextColor(ink);
      printKeys(c, "[" + rowKeys_[i] + "]", 8, y + 31, 0, ink);
      bold(name, 50, y + (text.length() ? 22 : 31), ink);
      if (text.length()) small(text, 50, y + 42, ink);
    }
    if (on) glow(c, 0, y + 1, KW, kh - 1, 32, 8);
    i++;
  }

  // The rows.
  const int RX = 164, RW = 300, at = d["at"] | -1, rows = max(1, (int)d["r"].size()), rh = (high - 6) / rows;
  i = 0;
  for (JsonArray r : d["r"].as<JsonArray>()) {
    const int y = top + 3 + i * rh, base = y + (rh + 11) / 2, bar = r[2] | -1;
    const uint16_t ink = BLACK;
    small(r[0] | "", RX + 8, base, ink);
    small(cut(r[1] | "", bar >= 0 ? 122 : 170), RX + 30, base, ink);
    if (bar >= 0) {
      c.drawRect(RX + 158, base - 9, 70, 8, ink);
      c.fillRect(RX + 158, base - 9, 70L * min(bar, 1000) / 1000, 8, ink);
    }
    smallRight(r[3] | "", RX + RW - 8, base, ink);
    if (i == at) { c.fillRect(RX, y, 4, rh - 1, BLACK); glow(c, RX + 4, y, RW - 4, rh - 1, 32, 8); }
    i++;
  }

  // The slots.
  const int SX = 492, SW = W - 8 - SX, slot = d["slot"] | -1, slots = d["n"] | 0, more = d["x"].size(), MH = 20;
  const int sh = slots ? (high - 30 - more * MH) / slots : 0, mid = (sh + 12) / 2;   // mid: a slot's baseline
  small(cut(d["h"] | "", SW - 8), SX + 8, top + 20, BLACK);
  for (i = 0; i < slots; i++) {
    const int y = top + 28 + i * sh;
    JsonArray s = d["s"][i];
    const uint16_t ink = BLACK;
    c.drawRect(SX, y, SW, sh - 2, BLACK);
    auto picked = [&] { if (i == slot) { c.fillRect(SX, y, 5, sh - 2, BLACK); glow(c, SX + 5, y + 1, SW - 6, sh - 4, 32, 8); } };
    if (s.isNull()) { picked(); continue; }
    const int on = s[0] | 0;
    if (on < 0) { small(s[1] | "", SX + 28, y + mid - 2, ink); picked(); continue; }
    c.drawRect(SX + 8, y + sh / 2 - 6, 11, 11, ink);
    if (on) c.fillRect(SX + 10, y + sh / 2 - 4, 7, 7, ink);
    if (sh >= 26) bold(s[1] | "", SX + 28, y + mid, ink);
    else { c.setTextColor(ink); c.setFont(&FreeSansBold9pt7b); printText(c, s[1] | "", SX + 28, y + mid - 1, 12, ink); }
    smallRight(s[2] | "", SX + SW - 8, y + mid - 1, ink);
    picked();
    if (i == slot && (d["move"] | 0)) {
      const int ax = SX - 14;
      c.fillTriangle(ax, y + 1, ax - 7, y + 9, ax + 7, y + 9, BLACK);
      c.fillTriangle(ax, y + sh - 3, ax - 7, y + sh - 11, ax + 7, y + sh - 11, BLACK);
    }
  }
  for (i = 0; i < more; i++) {   // lines with a bar under the slots
    const int y = top + 30 + slots * sh + i * MH;
    JsonArray x = d["x"][i];
    const uint16_t ink = BLACK;
    small(x[0] | "", SX + 8, y + 15, ink);
    c.drawRect(SX + 110, y + 6, 100, 8, ink);
    c.fillRect(SX + 110, y + 6, 100L * constrain((int)(x[1] | 0), 0, 1000) / 1000, 8, ink);
    smallRight(x[2] | "", SX + SW - 8, y + 15, ink);
    if (slots + i == slot) { c.fillRect(SX, y, 5, MH - 1, BLACK); glow(c, SX + 5, y, SW - 5, MH - 1, 32, 8); }
  }
}

// Puts texts over a picture: `text` has them alone, as the canvas had them before the picture was drawn on it. A rim of
// 4 pixels around them is cleared.
static void overlay(GFXcanvas1& c, const uint8_t* text, int y0, int h) {
  static const int R = 4, SIDE[R + 1] = {4, 4, 3, 3, 1}, B = W / 8;   // how far the rim goes sideways, by rows up or down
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

void Ui::renderPage(Node& n) {
  GFXcanvas1& c = panel_->canvas;
  c.setTextColor(BLACK);
  for (int k : n.kids) {
    Node& kid = nodes_[k];
    if (kid.keys) { printKeys(c, kid.text, kid.px, kid.py, 190, BLACK); continue; }
    c.setFont(FONTS[kid.font]);
    c.setCursor(kid.px, kid.py);
    c.print(kid.kind == 't' || kid.name.isEmpty() ? kid.text : kid.name + "  " + kid.text);
  }
  Picture* p = pictures_[n.pic];   // a program may change it at any time
  if (!p || !n.picH) return;
  static uint8_t* texts = nullptr;
  if (p->under() && !texts) texts = (uint8_t*)malloc(Panel::BYTES);
  const bool over = p->under() && texts;
  if (over) memcpy(texts, c.getBuffer() + n.picY * (W / 8), n.picH * (W / 8));
  p->draw(c, n.picY, n.picH);
  if (over) overlay(c, texts, n.picY, n.picH);
}

void Ui::render() {
  GFXcanvas1& c = panel_->canvas;
  c.fillScreen(WHITE);
  if (!ready_ || cur_ < 0) {
    c.setTextColor(BLACK);
    c.setFont(&FreeSansBold18pt7b);
    c.setCursor(24, 120);
    c.print("Waiting for a host");
    c.setFont(&FreeSans9pt7b);
    c.setCursor(24, 160);
    c.print("eink terminal, serial link at 230400 baud");
    return;
  }
  Node& n = nodes_[cur_];
  if (n.kind == 'p') renderPage(n);
  else if (n.kind == 'g') renderGrid(n);
  else if (n.kind == 'd') renderDesk(n);
  else renderMenu(n);
  if (tabs_.size()) { if (!n.full) renderTabs(); }
  else if (n.kind != 'p' && hint().length()) {
    c.drawFastHLine(0, H - HINT_H + 2, W, BLACK);
    printKeys(c, hint(), 12, H - 10, 190, BLACK);
  }
}

void Ui::sendShot() {
  const uint8_t* buf = panel_->canvas.getBuffer();
  uint8_t part[4 + 1024];
  for (uint32_t off = 0; off < (uint32_t)Panel::BYTES; off += 1024) {
    int n = min(1024, Panel::BYTES - (int)off);
    memcpy(part, &off, 4);
    memcpy(part + 4, buf + off, n);
    link_->send(CH_SHOT, part, n + 4);
  }
  JsonDocument d;
  d["t"] = "shot_end"; d["w"] = W; d["h"] = H; d["bytes"] = Panel::BYTES;
  sendJson(link_, d);
}

void Ui::tick() {
  uint32_t now = millis();
  if (!ready_ && now - lastHello_ >= 2000) {
    lastHello_ = now;
    JsonDocument d;
    d["t"] = "hello"; d["w"] = W; d["h"] = H;
    sendJson(link_, d);
    if (other_) sendJson(other_, d);   // whichever link has a host on it
  }
  const int pic = cur_ >= 0 ? nodes_[cur_].pic : 0;
  if (pictureShown(pic) && pictures_[pic]->fresh() && now - lastShow_ >= PICTURE_PAUSE_MS) { dirty_ = true; lastPicture_ = now; }
  const int partials = panel_->partials();
  const bool moving = pictureShown(pic) && lastPicture_ && now - lastPicture_ < PICTURE_REST_MS && partials < PICTURE_FULL_AFTER;
  const bool due = !moving && (trails_ ? partials >= TRAILS_FULL_AFTER || (partials && now - lastFull_ > TRAILS_FULL_MS) : partials >= FULL_AFTER ||
                      (partials >= TIDY_AFTER && now - lastActivity_ > TIDY_IDLE_MS && now - lastShow_ > TIDY_STILL_MS));
  bool full = panel_->turned() || wipe_ || (!dirty_ && due && now - lastActivity_ > FULL_IDLE_MS);
  if (dirty_ || full) {
    dirty_ = false;
    if (full) { wipe_ = false; lastFull_ = now; }
    const uint32_t from = millis();
    render();
    drawMs_ = millis() - from;
    uint32_t ms = panel_->show(full, pictureShown(pic) ? pictures_[pic]->seenAt() : 0, &dirty_);
    lastShow_ = millis();
    if (ms && !full) refreshMs_ = lastShow_ - from;
    if (ms) {
      JsonDocument d;
      d["t"] = "drawn"; d["ms"] = ms; d["full"] = full ? 1 : 0; d["n"] = panel_->partials();
      sendJson(link_, d);
    }
  } else if (shot_) {
    shot_ = false;
    sendShot();
  }
}

}
