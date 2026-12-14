#pragma once
#include "SPI.h"
struct Adafruit_ST7789 {
  Adafruit_ST7789(SPIClass *, int, int, int) {}
  void init(int, int) {} void setRotation(int) {} void setSPISpeed(uint32_t) {} void fillScreen(uint16_t) {}
  void startWrite() {} void endWrite() {} void setAddrWindow(int, int, int, int) {}
};
