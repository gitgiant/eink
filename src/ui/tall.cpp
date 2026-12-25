// The terminal's screens on an upright panel, 272 wide and 792 high: narrow, so everything goes from edge to edge, and
// high, so a list shows as many lines as fit. From the top: the tabs as symbols, a title line, the screen, a bar.
#include "ui.h"
#include "ink.h"
#include <ArduinoJson.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>

namespace eink {

static const int TAB_H = 40, LIST_Y = 72, FOOT_Y = 753, WIDE = H, HIGH_ = W;
// A case may cover up to 5 pixels at each side: text and thin lines keep EDGE away from it, only what is solid goes on.
static const int EDGE = 6, LEFT = 8, RIGHT = WIDE - 24;   // of a line's text and bar; right of it are the row keys' numbers

static void say(GFXcanvas1& c, const GFXfont* f, const String& s, int x, int y, uint16_t ink = BLACK) {
  c.setFont(f);
  c.setTextColor(ink);
  printText(c, s, x, y, 12, ink);
}
static void sayRight(GFXcanvas1& c, const GFXfont* f, const String& s, int x, int y, uint16_t ink = BLACK) {
  c.setFont(f);
  say(c, f, s, x - symbolsWidth(c, s, 12), y, ink);
}
static void bar(GFXcanvas1& c, int x, int y, int w, int h, int of1000) {
  c.drawRect(x, y, w, h, BLACK);
  c.fillRect(x, y, (long)w * constrain(of1000, 0, 1000) / 1000, h, BLACK);
}
static void number(GFXcanvas1& c, int x, int y, int key) {   // a row key: its number, white on black
  c.fillRect(x, y, 13, 19, BLACK);
  say(c, &FreeSansBold9pt7b, String(key + 1), x + 2, y + 15, WHITE);
}
static void picked(GFXcanvas1& c, int y, int w, int h, bool turning) {
  if (turning) {
    const int x = EDGE - 1, in = min(w, WIDE - EDGE + 1) - x;
    c.drawRect(x, y, in, h, BLACK);
    c.drawRect(x + 1, y + 1, in - 2, h - 2, BLACK);
    glow(c, x + 2, y + 2, in - 4, h - 4, 34, 14);
  } else { c.fillRect(0, y, EDGE, h, BLACK); glow(c, EDGE, y, w - EDGE, h, 27, 4); }
}

Ui::Tall Ui::tallLayout(const Node& n) const {
  const int y = n.kind != 'd' && n.kind != 'p' && n.picH ? n.picY + n.picH + 4 : LIST_Y, room = FOOT_Y - y;
  const int least = n.keys ? 74 : n.kind == 'l' ? 34 : 37;
  return {y, least, room / least};
}

std::vector<int> Ui::tallKeys(const Node& n) const {
  std::vector<int> can, to;
  const int keys = max(1, (int)rowKeys_.size());
  if (n.kind == 'l') { if (!n.keys) for (int i = 0; i < (int)n.items.size(); i++) can.push_back(i); }
  else if (n.kind == 'm') {   // of a menu of menus, those
    const std::vector<Line> all = lines(n);
    for (int i = 0; i < (int)all.size(); i++) if (!all[i].sub) can.push_back(i);
  }
  int at = 0;   // four at a time: those around the cursor
  while (at + keys < (int)can.size() && can[at + keys] <= n.cursor) at += keys;
  for (int i = at; i < min(at + keys, (int)can.size()); i++) to.push_back(can[i]);
  return to;
}

void Ui::tallMenu(Node& n) {
  GFXcanvas1& c = panel_->canvas;
  const Tall t = tallLayout(n);
  const std::vector<Line> all = lines(n);
  const bool list = n.kind == 'l', grid = n.kind == 'g';
  const int count = list ? n.items.size() : all.size(), shown = min(t.rows, count);
  const int RIGHT = rowCaps_ ? ::eink::RIGHT : WIDE - (count > shown ? 14 : 8);   // without key caps the rows go on to the edge
  const int h = shown ? min((FOOT_Y - t.y) / shown, n.keys ? 90 : t.h + 7) : t.h, on = grid ? n.value : n.cursor;
  const std::vector<int> keys = rowCaps_ ? tallKeys(n) : std::vector<int>();
  bool heads = false;
  for (const Line& l : all) heads |= l.sub;
  for (int i = 0; i < shown && n.top + i < count; i++) {
    const int k = n.top + i, y = t.y + i * h;
    if (n.keys && list) {   // about buttons: more than a line of text
      const int bar = n.items[k].indexOf('|');
      wrapKeys(c, bar > 0 && bar > 12 ? n.items[k].substring(0, bar) + "\n" + n.items[k].substring(bar + 1) : n.items[k], LEFT, y + 20, WIDE - 14, bar > 12 ? 0 : 44, 23, BLACK);
      if (k == on) picked(c, y, WIDE - 11, h - 2, false);
      continue;
    }
    String name, value;
    int full = -1;
    bool head = false, sub = false;
    if (list) { name = n.items[k]; if (k == n.sel) value = "now"; }
    else {
      const Node& kid = nodes_[all[k].node];
      sub = all[k].sub;
      head = heads && !sub && kid.kind == 'm';
      name = kid.name;
      value = kid.text;
      if (strchr("mpgd", kid.kind)) value = kid.text.length() ? kid.text + " >" : String(">");
      else if (kid.kind == 'l') value = kid.sel >= 0 && kid.sel < (int)kid.items.size() ? kid.items[kid.sel] : String(">");
      else if (kid.kind == 'v' && kid.max > 1) full = 1000L * kid.value / kid.max;
    }
    if (head && i) c.drawFastHLine(0, y, WIDE, BLACK);
    const int x = sub ? LEFT + 8 : LEFT, base = y + h / 2 + (full >= 0 ? 2 : head ? 7 : 5);
    const GFXfont* f = head ? &FreeSansBold12pt7b : sub ? &FreeSans9pt7b : &FreeSansBold9pt7b;
    c.setFont(&FreeSans9pt7b);
    const int wanted = symbolsWidth(c, value, 12);
    c.setFont(f);
    const int wide = symbolsWidth(c, name, 12);
    if (x + wide + 8 + wanted > RIGHT && f == &FreeSansBold12pt7b) f = &FreeSansBold9pt7b;
    c.setFont(f);
    name = cutTo(c, name, value.length() ? max(RIGHT - x - 8 - wanted, 110) : RIGHT - x, 12);
    const int from = x + symbolsWidth(c, name, 12) + 8;
    say(c, f, name, x, base);
    c.setFont(&FreeSans9pt7b);
    const bool opens = value.endsWith(" >");
    if (opens) value = value.substring(0, value.length() - 2);
    value = cutTo(c, value, RIGHT - from - (opens ? 14 : 0), 12);
    sayRight(c, &FreeSans9pt7b, opens ? value + " >" : value, RIGHT, base);
    if (full >= 0) bar(c, x, base + 5, RIGHT - x, 6, full);
    if (k == on) picked(c, y + (head && i), rowCaps_ ? WIDE - 21 : count > shown ? WIDE - 11 : WIDE, h - 1 - (head && i), editing_);
    for (size_t j = 0; j < keys.size(); j++) if (keys[j] == k) number(c, WIDE - 19, y + (h - 19) / 2, j);
  }
  if (count > shown) {   // where the window is in the list: at the edge, under the numbers
    const int track = shown * h, th = max(14, track * shown / count), ty = t.y + (long)(track - th) * n.top / (count - shown);
    for (int y = t.y; y < t.y + track; y++) if (y & 1 || (y >= ty && y < ty + th)) c.drawPixel(WIDE - 7, y, BLACK);
    for (int y = ty; y < ty + th; y++) c.drawPixel(WIDE - 8, y, BLACK), c.drawPixel(WIDE - 9, y, BLACK);
    for (size_t j = 0; j < keys.size(); j++) if (keys[j] >= n.top && keys[j] < n.top + shown) number(c, WIDE - 19, t.y + (keys[j] - n.top) * h + (h - 19) / 2, j);
  }
  if (!count) say(c, &FreeSans9pt7b, "(empty)", LEFT, t.y + 24);
}

// The rows with their bars, below them what the row keys do, then the slots and the lines under them.
void Ui::tallDesk(Node& n) {
  GFXcanvas1& c = panel_->canvas;
  if (n.picH) { if (Picture* p = pictures_[n.pic]) p->draw(c, n.picY, n.picH); return; }
  JsonDocument d;
  if (deserializeJson(d, n.text)) return;
  const int rows = d["r"].size(), at = d["at"] | -1, slots = d["n"] | 0, more = d["x"].size(), slot = d["slot"] | -1;
  const bool deep = slot >= 0;
  const int KEYS = 72, SLOT = 25, below = KEYS + 28 + slots * SLOT + more * 25;
  const int rh = min(42, (FOOT_Y - LIST_Y - below) / max(rows, 1));
  int i = 0, y = LIST_Y;
  for (JsonArray r : d["r"].as<JsonArray>()) {
    const int level = r[2] | -1;
    const bool channel = r.size() > 4;
    const int right = channel ? 178 : WIDE - 8, base = y + rh / 2 - 2;
    const String num = r[0] | "", value = r[3] | "";
    c.setFont(&FreeSans9pt7b);
    const int room = right - LEFT - textWidth(c, value) - 6;
    c.setFont(&FreeSansBold9pt7b);
    const String name = (num.length() ? num + " " : num) + (const char*)(r[1] | "");
    const GFXfont* f = textWidth(c, name) <= room ? &FreeSansBold9pt7b : &FreeSans9pt7b;
    c.setFont(f);
    say(c, f, cutTo(c, name, room, 12), LEFT, base);
    sayRight(c, &FreeSans9pt7b, value, right, base);
    if (level >= 0) bar(c, LEFT, base + 5, right - LEFT, 8, level);
    if (channel) {
      const int pan = r[4] | 0, px = 204 + pan / 5;
      const String side = !pan ? String("C") : String(pan < 0 ? "L" : "R") + String(abs(pan));
      c.setFont(&FreeSans9pt7b);
      say(c, &FreeSans9pt7b, side, 204 - textWidth(c, side) / 2, base);
      c.drawRect(183, base + 5, 42, 8, BLACK);
      c.fillRect(px - 2, base + 2, 5, 14, BLACK);
      for (int k = 0; k < 2; k++) {
        const bool lit = (r[5 + k] | 0) != 0;
        const int x = 229 + 18 * k, by = y + rh / 2 - 11;
        if (lit) c.fillRect(x, by, 17, 22, BLACK); else c.drawRect(x, by, 17, 22, BLACK);
        say(c, &FreeSans9pt7b, k ? "S" : "M", x + (k ? 3 : 1), by + 17, lit ? WHITE : BLACK);
      }
    }
    if (i == at) picked(c, y, WIDE, rh - 1, false);
    y += rh;
    i++;
  }
  c.drawFastHLine(0, y, WIDE, BLACK);
  c.drawFastHLine(0, y + 2, WIDE, BLACK);
  y += 3;
  i = 0;
  for (JsonArray k : d["k"].as<JsonArray>()) {
    const String name = k[0] | "", text = k[1] | "";
    const int x = EDGE + i * 65;
    if (i) c.drawFastVLine(x, y, KEYS - 3, BLACK);
    if (name.length()) {
      c.setFont(&FreeSansBold9pt7b);
      const bool fits = textWidth(c, name) <= 62;
      c.setFont(fits ? &FreeSansBold9pt7b : &FreeSans9pt7b);
      printTight(c, name, x + 2, y + 18, 62, BLACK);
      c.setFont(&FreeSans9pt7b);
      say(c, &FreeSans9pt7b, cutTo(c, text, 60, 12), x + 3, y + 39);
      c.setFont(&FreeSans9pt7b);   // under it, the key that does it
      if (i < (int)rowKeys_.size()) printKeys(c, "[" + rowKeys_[i] + "]", x + (65 - textWidth(c, rowKeys_[i]) - 12) / 2, y + 62, 0, BLACK);
      if ((k[2] | 0) != 0) glow(c, x + 1, y, 63, KEYS - 3, 32, 12);
    }
    i++;
  }
  y += KEYS - 3;
  c.drawFastHLine(0, y, WIDE, BLACK);
  c.setFont(&FreeSansBold9pt7b);
  say(c, &FreeSansBold9pt7b, cutTo(c, String("Effects on ") + (const char*)(d["h"] | ""), WIDE - 16, 12), LEFT, y + 19);
  y += 27;
  for (i = 0; i < slots; i++, y += SLOT) {
    JsonArray s = d["s"][i];
    const bool here = deep && i == slot;
    if (!s.isNull()) {
      const int on = s[0] | 0;
      c.drawRect(EDGE, y, WIDE - 2 * EDGE, SLOT - 2, BLACK);
      if (on >= 0) { c.drawRect(12, y + 6, 11, 11, BLACK); if (on) c.fillRect(14, y + 8, 7, 7, BLACK); }
      say(c, on < 0 ? &FreeSans9pt7b : &FreeSansBold9pt7b, s[1] | "", on < 0 ? 12 : 29, y + 17);
      sayRight(c, &FreeSans9pt7b, s[2] | "", WIDE - 12, y + 17);
    }
    if (!here) continue;
    if (d["move"] | 0) {
      c.fillTriangle(WIDE / 2, y + 3, WIDE / 2 - 6, y + 10, WIDE / 2 + 6, y + 10, BLACK);
      c.fillTriangle(WIDE / 2, y + SLOT - 5, WIDE / 2 - 6, y + SLOT - 12, WIDE / 2 + 6, y + SLOT - 12, BLACK);
    }
    picked(c, y, WIDE, SLOT - 2, false);
  }
  for (i = 0; i < more; i++, y += 25) {
    JsonArray x = d["x"][i];
    say(c, &FreeSans9pt7b, x[0] | "", LEFT, y + 17);
    bar(c, 76, y + 7, 136, 9, x[1] | 0);
    sayRight(c, &FreeSans9pt7b, x[2] | "", WIDE - 8, y + 17);
    if (deep && slots + i == slot) picked(c, y, WIDE, 24, false);
  }
}

// The tabs, the title and the foot.
void Ui::tallFrame(Node& n) {
  GFXcanvas1& c = panel_->canvas;
  const int on = tabOf(cur_), tabs = tabs_.size();
  for (int i = 0; i < tabs; i++) {
    const int w = WIDE / tabs, x = i * w;
    const String& name = nodes_[tabs_[i]].name;
    const bool symbol = name.length() && (uint8_t)name[0] >= 0x80;
    c.setFont(&FreeSansBold12pt7b);
    c.setTextColor(BLACK);
    const String mark = symbol ? name.substring(0, 3) : cutTo(c, name, w - 6, 16);
    if (i) c.drawFastVLine(x, 0, TAB_H - 1, BLACK);
    if (i == on) {
      glow(c, x + 1, 0, w - 1, TAB_H - 4, 36, 14);
      c.fillRect(x, TAB_H - 5, w, 4, BLACK);
      const int r = symbolsWidth(c, mark, 16) / 2 + 6;
      c.fillRoundRect(x + w / 2 - r, 4, 2 * r, 29, 14, WHITE);
    }
    printText(c, mark, x + (w - symbolsWidth(c, mark, 16)) / 2, 27, 16, BLACK);
  }
  if (tabs) c.drawFastHLine(0, TAB_H - 1, WIDE, BLACK);
  String title = n.name;
  if (title.length() && (uint8_t)title[0] >= 0x80) title = title.substring(title.indexOf(' ') + 1);
  c.setFont(&FreeSansBold12pt7b);
  title = cutTo(c, title, WIDE - 16, 16);
  c.setTextColor(BLACK);
  const int end = printText(c, title, LEFT, 63, 16, BLACK);
  String info = barHead_;
  if (n.kind == 'l' && !n.keys && n.items.size() > 4) info = String(n.cursor + 1) + " of " + String(n.items.size());
  c.setFont(&FreeSans9pt7b);
  sayRight(c, &FreeSans9pt7b, cutTo(c, info, WIDE - 8 - end - 10, 12), WIDE - 7, 63);
  // The foot: a line on top, dots from the left's solid part to the right.
  c.setFont(&FreeSans9pt7b);
  const int right = WIDE - 7 - symbolsWidth(c, bar_, 14);
  const GFXfont* f = &FreeSansBold12pt7b;
  c.setFont(f);
  if (7 + symbolsWidth(c, barLeft_, 16) > right - 26) c.setFont(f = &FreeSansBold9pt7b);
  const String left = cutTo(c, barLeft_, right - 20, 16);
  const int to = 7 + symbolsWidth(c, left, 16) + 8;
  shade(c, FOOT_Y, HIGH_ - FOOT_Y, to, max(to + 1, right - 8));
  c.setTextColor(WHITE);
  printText(c, left, 7, FOOT_Y + 26, 14, WHITE);
  c.setFont(&FreeSans9pt7b);
  c.setTextColor(BLACK);
  printText(c, bar_, right, FOOT_Y + 25, 14, BLACK);
}

void Ui::renderTall(Node& n) {
  if (n.kind == 'p') { renderPage(n); if (!n.full) tallFrame(n); return; }
  if (n.kind == 'd') tallDesk(n);
  else {
    if (n.picH && pictures_[n.pic]) pictures_[n.pic]->draw(panel_->canvas, n.picY, n.picH);
    tallMenu(n);
  }
  tallFrame(n);
}

}
