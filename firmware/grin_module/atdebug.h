// Modem AT trafiğini USB konsola da yazan ince sarmalayıcı (yalnız MODEM_AT_DEBUG 1 iken kullanılır).
// ">>" modeme giden, "<<" modemden gelen. Sorun gidermek içindir; sahada kapalı olmalı (çıktıda IMEI vb. görünebilir).
#pragma once
#include <Arduino.h>

class AtDebugStream : public Stream {
 public:
  explicit AtDebugStream(Stream& s) : s(s) {}
  int available() override { return s.available(); }
  int read() override {
    int c = s.read();
    if (c >= 0) { if (dir != 1) { Serial.printf("\n[%lu] << ", (unsigned long)millis()); dir = 1; } Serial.write((uint8_t)c); }
    return c;
  }
  int peek() override { return s.peek(); }
  void flush() override { s.flush(); }
  size_t write(uint8_t c) override {
    if (dir != 2) { Serial.printf("\n[%lu] >> ", (unsigned long)millis()); dir = 2; }
    Serial.write(c);
    return s.write(c);
  }
  using Print::write;
 private:
  Stream& s;
  uint8_t dir = 0;
};
