#pragma once
#include <stdint.h>
#include <string>
#include <string.h>
// Minimal stand-in: text calls are recorded, pixels go through drawPixel.
class Adafruit_GFX {
 public:
  Adafruit_GFX(int16_t w, int16_t h) : w_(w), h_(h) {}
  virtual ~Adafruit_GFX() {}
  virtual void drawPixel(int16_t x, int16_t y, uint16_t c) = 0;
  virtual void fillScreen(uint16_t c) { fillRect(0, 0, w_, h_, c); }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) { for (int i = x; i < x + w; i++) for (int j = y; j < y + h; j++) drawPixel(i, j, c); }
  void drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) { fillRect(x, y, w, 1, c); fillRect(x, y + h - 1, w, 1, c); fillRect(x, y, 1, h, c); fillRect(x + w - 1, y, 1, h, c); }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t c) { fillRect(x, y, w, 1, c); }
  void setTextSize(int) {} void setTextWrap(bool) {} void setTextColor(uint16_t) {}
  void setCursor(int16_t x, int16_t y) { text += "\n"; cx_ = x; cy_ = y; }
  // Crude stand-in for text: one pixel pattern per character, so the canvas
  // changes when the text does
  void print(const char *s) {
    text += s;
    for (int i = 0; s[i]; i++) {
      unsigned c = (unsigned char)s[i];
      for (int b = 0; b < 7; b++) if (c & (1u << b)) drawPixel(cx_ + i * 6 + b % 5, cy_ + b / 5 + 2, 1);
    }
    cx_ += 6 * (int16_t)strlen(s);
  }
  std::string text;
 protected:
  int16_t w_, h_;
  int16_t cx_ = 0, cy_ = 0;
};
