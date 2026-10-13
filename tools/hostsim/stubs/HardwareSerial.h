#pragma once
#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "WString.h"

#define SERIAL_8N1 0x800001c

class HardwareSerial {
 public:
  explicit HardwareSerial(int uart) : uart_(uart) {}
  void begin(unsigned long baud, uint32_t config = SERIAL_8N1, int8_t rxPin = -1,
             int8_t txPin = -1);
  size_t setRxBufferSize(size_t size) { return size; }
  int available();
  int read();
  size_t print(const char* text);
  size_t println(const char* text);
  size_t println();
  size_t print(const String& text) { return print(text.c_str()); }
  size_t println(const String& text) { return println(text.c_str()); }
  size_t print(char c) {
    char b[2] = {c, 0};
    return print(b);
  }
  void end() {}
  size_t printf(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
  void flush() {}

  // Simulation side
  std::string input;               // bytes the firmware will read
  std::vector<std::string> lines;  // complete lines the firmware wrote
  std::string partial;
  bool echo = false;

 private:
  void emit(const char* text);
  int uart_;
};

extern HardwareSerial Serial;
extern HardwareSerial Serial1;
