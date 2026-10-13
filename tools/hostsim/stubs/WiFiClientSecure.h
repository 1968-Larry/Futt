#pragma once
class WiFiClientSecure {
 public:
  void setInsecure() {}
  void setTimeout(unsigned long ms) { (void)ms; }
};
