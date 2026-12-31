// Draws a text as one block per letter. Enough to tell two pictures apart.
#pragma once
#include <Arduino.h>
struct GFXfont { uint8_t size; };
class Adafruit_GFX {
 public:
  Adafruit_GFX(int16_t w, int16_t h) : WIDTH(w), HEIGHT(h) {}
  virtual ~Adafruit_GFX() {}
  virtual void drawPixel(int16_t x, int16_t y, uint16_t color) = 0;
  virtual void fillScreen(uint16_t color) { fillRect(0, 0, width(), height(), color); }
  void setRotation(uint8_t r) { rotation_ = r & 3; }
  uint8_t getRotation() const { return rotation_; }
  int16_t width() const { return rotation_ & 1 ? HEIGHT : WIDTH; }
  int16_t height() const { return rotation_ & 1 ? WIDTH : HEIGHT; }
  void setFont(const GFXfont* f) { size_ = f->size; }
  void setTextColor(uint16_t c) { color_ = c; }
  void setTextWrap(bool) {}
  void setCursor(int16_t x, int16_t y) { x_ = x; y_ = y; }
  void getTextBounds(const char* s, int16_t x, int16_t y, int16_t* x1, int16_t* y1, uint16_t* w, uint16_t* h) {
    *x1 = x; *y1 = y - size_; *w = uint16_t(strlen(s) * size_); *h = size_;
  }
  void print(const char* s) {
    for (; *s; s++, x_ += size_) fillRect(x_, y_ - size_, (*s % 8) + 1, size_, color_);
  }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) {
    for (int16_t i = 0; i < w; i++) for (int16_t j = 0; j < h; j++) drawPixel(x + i, y + j, c);
  }
  void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t, uint16_t c) { fillRect(x0, y0, x1 - x0 + 1, 1, c); }

 protected:
  const int16_t WIDTH, HEIGHT;

 private:
  uint8_t rotation_ = 0, size_ = 9;
  uint16_t color_ = 0;
  int16_t x_ = 0, y_ = 0;
};
