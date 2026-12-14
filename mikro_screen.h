// Adafruit_GFX canvas in the Mikro's native screen format, so we get text,
// fonts and shapes for free.
#pragma once
#include <Adafruit_GFX.h>
#include <string.h>
#include "mikro_hw.h"

class MikroScreen : public Adafruit_GFX {
 public:
  MikroScreen() : Adafruit_GFX(SCREEN_W, SCREEN_H) { clear(); }

  void clear() { memset(buf_, 0xff, sizeof(buf_)); }  // all pixels off

  void drawPixel(int16_t x, int16_t y, uint16_t color) override {
    if (x < 0 || y < 0 || x >= SCREEN_W || y >= SCREEN_H) return;
    uint8_t &b = buf_[(y / 8) * SCREEN_W + x];
    uint8_t mask = 1u << (y % 8);
    if (color) b &= ~mask;  // cleared bit = lit pixel
    else b |= mask;
  }

  void fillScreen(uint16_t color) override { memset(buf_, color ? 0x00 : 0xff, sizeof(buf_)); }

  const uint8_t *half(int i) const { return buf_ + i * 256; }

 private:
  uint8_t buf_[SCREEN_BYTES];
};
