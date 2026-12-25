// What the terminal's screens are drawn with, on a canvas of either shape (Panel::tall).
#pragma once
#include <Arduino.h>
#include "../board/panel.h"

namespace eink {

// What is picked: grey dots behind what stands there already, from `from` 64ths of ink at the left to `to` at the right.
void glow(GFXcanvas1& c, int x, int y, int w, int h, int from, int to);
void shade(GFXcanvas1& c, int y, int h, int x0, int x1);
void overlay(GFXcanvas1& c, const uint8_t* text, int y0, int h);
int textWidth(GFXcanvas1& c, const String& s);
int symbolsWidth(GFXcanvas1& c, String s, int size);
int printText(GFXcanvas1& c, const String& s, int x, int y, int size, uint16_t ink);
void printKeys(GFXcanvas1& c, const String& s, int x, int y, int column, uint16_t ink);
int wrapKeys(GFXcanvas1& c, const String& s, int x, int y, int right, int column, int gap, uint16_t ink);
void printTight(GFXcanvas1& c, const String& s, int x, int y, int room, uint16_t ink);   // a word a little too wide: its letters closer together
String cutTo(GFXcanvas1& c, String s, int room, int size);   // what fits of it, in the font that is set

}
