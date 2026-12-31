// What the real Adafruit GFX library needs of the Arduino core.
#pragma once
#include <Arduino.h>
#define radians(degrees) ((degrees) * 3.14159265f / 180)
class __FlashStringHelper;
class String {
 public:
  unsigned length() const { return 0; }
  const char* c_str() const { return ""; }
};
class Print {
 public:
  virtual ~Print() {}
  virtual size_t write(uint8_t) = 0;
  size_t print(const char* s) { size_t n = 0; for (; *s; s++) n += write((uint8_t)*s); return n; }
};
