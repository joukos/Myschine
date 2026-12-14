#pragma once
#include <stdint.h>
#include <string.h>
#include <stddef.h>
#include <stdio.h>
#include <math.h>
extern uint32_t g_millis;
inline uint32_t millis() { return g_millis; }
inline uint32_t micros() { return g_millis * 1000u; }
#define LED_BUILTIN 13
#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define NOPIN 0xff
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
inline int digitalRead(int) { return 1; }
inline void analogWrite(int, int) {}
inline void tight_loop_contents() {}
#define PROGMEM
#define pgm_read_byte(a) (*(const uint8_t *)(a))
#define pgm_read_word(a) (*(const uint16_t *)(a))
#define pgm_read_dword(a) (*(const uint32_t *)(a))
#define pgm_read_pointer(a) (*(void *const *)(a))
typedef bool boolean;
#ifndef min
template <class A, class B> auto min(A a, B b) -> decltype(a < b ? a : b) { return a < b ? a : b; }
template <class A, class B> auto max(A a, B b) -> decltype(a < b ? a : b) { return a > b ? a : b; }
#endif
#ifndef _swap_int16_t
#endif
class __FlashStringHelper;
#include <string>
class String : public std::string { public: using std::string::string; String(const std::string &s) : std::string(s) {} unsigned int length() const { return size(); } };
inline float radians(float d) { return d * 3.14159265f / 180.0f; }
class Print {
 public:
  virtual ~Print() {}
  virtual size_t write(uint8_t) = 0;
  virtual size_t write(const uint8_t *b, size_t n) { size_t r = 0; while (n--) r += write(*b++); return r; }
  size_t print(const char *s) { return write((const uint8_t *)s, strlen(s)); }
  size_t print(char c) { return write((uint8_t)c); }
  size_t print(int v) { char b[16]; snprintf(b, 16, "%d", v); return print(b); }
  size_t println(const char *s) { return print(s) + print("\n"); }
};
