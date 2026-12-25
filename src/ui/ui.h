// The terminal's menus. A host describes a tree of nodes over the link (channel 0, one JSON
// object a frame); the terminal shows it, lets the dial and buttons move through it, and tells
// the host what was changed. It knows nothing about what the nodes mean.
//
// Node kinds ("k"):
//   "m" menu: a list of its children.            "p" page: its children drawn where they say.
//   "v" value: a whole number 0..max, with a text the host supplies ("440 Hz").
//   "t" text: a line the host sets.              "a" action: a thing to trigger.
//   "l" list: items the host supplies, one of which can be picked. Picking one goes back to the
//       list's parent, or with "stay":1 the list stays open (a file browser, say).
//   "g" grid: its value children drawn as cells, "cols" to a row (3 if not given), each with its
//       name, text and a bar. The grid's own value is the selected cell (counted from 0): the dial
//       turns that cell's value, the press selects the next cell (and says so, as a "v" of the grid).
//
//   "d" desk: a screen the host runs itself: four things for the row keys (see "tabs") at the left, rows with
//       a bar in the middle, one of them inverted, and slots at the right. The host sends all of it ("d" below)
//       and gets the keys. Its child nodes are menus that the host opens with "go"; Back in them returns to it.
//
// Host to terminal:
//   {"t":"reset"}                                   forget every node
//   {"t":"n","id":7,"p":2,"k":"v","n":"Cutoff","max":200,"v":120,"x":"1.2 kHz"}   add a node
//        on a page's child: "px","py" where, "f" font 0..3.
//        "keys":1: the node's text (or a list's items) explains buttons. [x] is drawn as a key cap
//        with x on it, and what follows a | starts at a second column.
//        Any text may hold the symbols ○ △ □ ✕ (as on some key caps).
//   {"t":"page","id":1,"dial":11,"ok":12}           on that page the dial turns value 11 and the
//                                                   press triggers node 12. "full":1: the page has the whole
//                                                   screen, without the tabs and the bar at the foot
//   {"t":"pic","id":1,"y":132,"h":104,"n":0}        that page has the terminal's own picture (Ui::picture, "n": which)
//                                                   in those rows, over what is there; "h":0: no picture. A desk
//                                                   with one is all picture: its host needs no "d", but gets its keys.
//                                                   Upright, a menu may have one: its lines begin below it
//   {"t":"ready","home":1,"menu":2}                 the tree is complete: show `home`
//   {"t":"v","id":7,"v":121,"x":"1.3 kHz"}          a value (and its text) changed; "x" alone for a text;
//                                                   "n" renames the node (a menu's or list's title),
//                                                   "max" gives a value a new range
//   {"t":"vs","s":[[7,121,"1.3 kHz"],...]}          the same for many
//   {"t":"l","id":9,"i":["A","B"],"sel":0}          a list's items; "cur":0 puts the cursor on one;
//                                                   "add":1 adds them to those it has, "more":1
//                                                   says another part follows (a long list comes
//                                                   in several messages)
//   {"t":"rows","id":3,"ids":[4,6]}                 which of its own nodes a menu shows, and in what order; the
//                                                   others stay, for another "rows". The cursor stays on its row
//   {"t":"go","id":9}                               open a node (its parent is where Back goes)
//   {"t":"d","id":4,"k":[["Level","88 %",0],...],   a desk: name, text and 1 for inverted, for each row key;
//    "r":[["1","Piano",880,"88 %"],...],"at":2,      rows: number, name, bar 0..1000 (-1 none), text; the inverted one;
//    "h":"Effects","s":[[1,"Echo","20 %"],...],      the slots' heading; slots: 1 on, 0 off, -1 no box; name, text;
//    "n":6,"x":[["To A",300,"30 %"]],                slots to draw; lines under them: name, bar 0..1000, text;
//    "slot":-1,"move":0,"deep":0}                    the inverted slot or line (-1 none), 1: with arrows; 1: Back is the
//                                                   host's (else it leaves the desk).
//                                                   Upright a row may go on: pan -100..100, 1 for muted, 1 for solo
//   {"t":"bar","x":"Ch 3  120 bpm"}                 the text at the right of the title bar ("l": see "tabs")
//                                                   "h": on an upright panel, at the right of the title
//   {"t":"hint","k":"m","x":"[Enter] choose"}       a line at the foot of the screen, written as with "keys",
//                                                   while a menu ("m"), list ("l") or grid ("g") is open, or
//                                                   a menu's value is being turned ("e"). Without one the
//                                                   rows use that space.
//   {"t":"tabs","ids":[2,3],"keys":["M1","M2"]}     these menus are tabs: their names stand along the top of
//                                                   every screen, in the open one the name of the
//                                                   menu below it (after the tab's symbol, if its
//                                                   name starts with one); menus show as many rows as there are "keys",
//                                                   each row with its key cap, and the bar is at the foot with
//                                                   "l" of "bar" at its left. A menu row's text stands before
//                                                   its >. "menus":0: the keys are only for desks ("d"), and
//                                                   menus show no key caps. Send it before "ready".
//   {"t":"tab","i":0}                               open a tab; if it is open, go back a level (from its top: home)
//   {"t":"pick","i":0}                              choose that row of those on the screen; a value being turned: done
//   {"t":"key","k":"up"}                            press a key (up, down, ok, menu, back)
//   {"t":"shot"}                                    send what is on the panel (channel 254, then shot_end)
// Terminal to host:
//   {"t":"hello","w":792,"h":272}                   every 2 s until "ready" (upright: 272, 792)
//
// An upright panel (Panel::tall) has narrow, dense screens (tall.cpp): the tabs as symbols, a title line, lists of as
// many lines as fit with the row keys as small numbers at the right edge, the bar at the foot. The messages are the same.
//   {"t":"v","id":7,"v":121}                        the user changed a value
//   {"t":"a","id":12}                               the user triggered an action
//   {"t":"p","id":9,"i":1}                          the user picked a list item
//   {"t":"open","id":5}                             a menu, list or page was opened
//   {"t":"key","k":"up","r":0}                      a key event (r: repeat count)
//   {"t":"d","id":4,"k":"up"}                       a key on a desk: up, down, ok, back, or pick with "i", the row key
//   {"t":"drawn","ms":470,"full":0,"n":3}           the panel was updated
//   {"t":"at","id":7}                               the cursor is on that node (in a menu: as it moves,
//                                                   and when the menu opens)
//   {"t":"edit","on":1}                             a menu's value is being turned (1) or not (0)
#pragma once
#include <Arduino.h>
#include <vector>
#include "../board/panel.h"
#include "../board/keys.h"
#include "../link/link.h"

namespace eink {

struct Node {
  int id = 0, parent = -1;
  char kind = 'm';
  String name, text;
  int max = 1, value = 0;
  int px = 0, py = 0, font = 1;   // on a page
  int cols = 3;                   // of a grid
  int dial = -1, ok = -1;         // of a page
  bool full = false;              // a page without the tabs and the foot
  std::vector<String> items;      // of a list
  int sel = -1;
  bool keys = false;              // its text explains buttons: [x] is a key cap
  bool stay = false;              // a list that stays open when an item is picked
  int picY = 0, picH = 0, pic = 0;   // of a page or desk: the rows of the picture, and which
  int cursor = 0, top = 0;        // where the user is in a menu or list
  std::vector<int> kids;          // indexes into the node table
};

// A picture that the terminal's program draws itself, on a page or desk that a host gives room ("pic").
class Picture {
 public:
  virtual bool fresh() = 0;                             // it has changed since it was last drawn
  virtual void draw(GFXcanvas1& c, int y, int h) = 0;   // fills those rows, all their width
  virtual uint32_t seenAt() { return 0; }                // when the one just drawn should be seen (millis; 0: at once)
  virtual bool under() const { return false; }          // the page's texts go over it, with a clear rim
};

class Ui {
 public:
  // With a second link the terminal says hello on both, and then talks on the one a host
  // answered on (heardOn).
  void begin(Panel& panel, Link& link, Keys& keys, Link* second = nullptr);
  void heardOn(Link& link);
  void onMessage(const uint8_t* data, int len);
  void onKey(const KeyEvent& e);
  void tick();
  // On: ghosts of old pictures stay, as full refreshes are rare. Off again wipes them with one.
  // May be called from another task.
  void trails(bool on) { if (trails_ && !on) wipe_ = true; trails_ = on; }
  bool trails() const { return trails_; }
  uint32_t refreshMs() const { return refreshMs_; }   // what the last partial refresh took, drawing it too
  static const int PICTURES = 2;
  bool tall() const { return panel_->isTall(); }      // the panel is upright: the screens are tall.cpp's
  uint32_t drawMs() const { return drawMs_; }         // the drawing of it alone
  void picture(Picture* p, int which = 0) { pictures_[which] = p; }
  bool pictureShown(int which = 0) const { return pictures_[which] && ready_ && cur_ >= 0 && nodes_[cur_].picH > 0 && nodes_[cur_].pic == which; }

 private:
  Panel* panel_ = nullptr;
  Link* link_ = nullptr;
  Link* other_ = nullptr;
  Keys* keys_ = nullptr;
  Picture* pictures_[PICTURES] = {};
  uint32_t lastShow_ = 0, lastPicture_ = 0, refreshMs_ = 470, drawMs_ = 0;
  std::vector<Node> nodes_;
  bool ready_ = false, dirty_ = true, editing_ = false, shot_ = false;
  int cur_ = -1, home_ = -1, menu_ = -1;   // node indexes
  String bar_, barLeft_, barHead_;
  std::vector<int> tabs_;                  // node indexes of the menus along the top
  bool rowCaps_ = true;                    // and they pick a menu's rows, not only what a desk says
  std::vector<String> rowKeys_;            // with tabs: the key cap of each row
  String hints_[4];                        // for HINTS in ui.cpp
  uint32_t lastActivity_ = 0, lastHello_ = 0, lastFull_ = 0;
  volatile bool trails_ = false, wipe_ = false;

  // A menu's lines. Upright, a menu of menus shows the first things of each under it (sub), which work there too.
  struct Line { int node; bool sub; };
  std::vector<Line> lines(const Node& n) const;
  int cursorNode(const Node& n) const;     // what a menu's cursor is on, -1: nothing
  int find(int id) const;
  // Takes a value the host sent; the panel is redrawn only if it is new.
  template <typename T> void set(T& was, const T& now) { if (!(was == now)) { was = now; dirty_ = true; } }
  void open(int index);
  void change(Node& n, int by, int repeat);
  void activate(int index);
  void openTab(int i);
  void pick(int i);
  int tabOf(int index) const;              // which tab a node is in, -1 for none
  const String& hint() const;              // for what is open now, "" for none
  int rows(const Node& n) const;           // how many of its rows fit
  void keepInView(Node& n);
  void render();
  void renderMenu(Node& n);
  void renderPage(Node& n);
  void renderGrid(Node& n);
  void renderTitle(Node& n);
  void renderTabs();
  void renderDesk(Node& n);
  struct Tall { int y, h, rows; };         // tall.cpp: where a menu's lines begin, how high they are, how many fit
  Tall tallLayout(const Node& n) const;
  std::vector<int> tallKeys(const Node& n) const;   // the lines that the row keys choose
  void renderTall(Node& n);
  void tallMenu(Node& n);
  void tallDesk(Node& n);
  void tallFrame(Node& n);
  void deskKey(const char* key, int i = 0);
  int rowHeight(const Node& n) const;
  void sayCursor();
  void setEditing(bool on);
  void row(const Node& n, int i, const String& name, const String& value, int bar, bool cursor, bool inverted, bool keys = false);
  void sendShot();
};

}
