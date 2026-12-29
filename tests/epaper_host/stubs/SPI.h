#pragma once
#include <Arduino.h>
#define SPI_MODE0 0
struct SPISettings { SPISettings() {} SPISettings(uint32_t, int, int) {} };
void panelByte(uint8_t value);
struct SPIClass {
  void begin(int = -1, int = -1, int = -1, int = -1) {}
  void end() {}
  void beginTransaction(SPISettings) {}
  void endTransaction() {}
  uint8_t transfer(uint8_t v) { panelByte(v); return 0; }
};
extern SPIClass SPI;
