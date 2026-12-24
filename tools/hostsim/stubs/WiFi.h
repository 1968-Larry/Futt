#pragma once
#include "WString.h"
#define WL_CONNECTED 3
class IPAddress {
 public:
  explicit IPAddress(const char* s = "0.0.0.0") : s_(s) {}
  String toString() const { return String(s_); }

 private:
  const char* s_;
};
class WiFiClass {
 public:
  int status() { return connected ? WL_CONNECTED : 6; }
  IPAddress localIP() { return IPAddress("192.168.1.50"); }
  IPAddress softAPIP() { return IPAddress("192.168.4.1"); }
  bool connected = false;
};
extern WiFiClass WiFi;
