// The few parts of the Arduino core that racelink_epaper.cpp and GxEPD2 use.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

typedef uint8_t byte;
#define PROGMEM
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define INPUT_PULLDOWN 3
#define MSBFIRST 1
#define F(x) x
#define pgm_read_byte(p) (*(const uint8_t*)(p))

extern uint32_t g_now;
void digitalWrite(int pin, int value);
int digitalRead(int pin);
void pinMode(int pin, int mode);
inline uint32_t millis() { return g_now; }
inline uint32_t micros() { return g_now * 1000u; }
inline void delay(uint32_t ms) { g_now += ms; }
inline void yield() {}

struct SerialStub {
  void begin(uint32_t) {}
  template <typename... A> void print(A...) {}
  template <typename... A> void println(A...) {}
};
extern SerialStub Serial;
