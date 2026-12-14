#pragma once
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
struct EEPROMClass {
  uint8_t d[4096]; int commits = 0; int size = 0;
  bool inited = false;
  void begin(int n) { size = n; if (!inited) memset(d, 0xff, sizeof d); inited = true; }
  template <class T> void get(int a, T &t) { memcpy(&t, d + a, sizeof t); }
  template <class T> void put(int a, const T &t) { if (a + (int)sizeof t > size) { printf("EEPROM OVERFLOW\n"); abort(); } memcpy(d + a, &t, sizeof t); }
  bool commit() { commits++; return true; }
};
extern EEPROMClass EEPROM;
