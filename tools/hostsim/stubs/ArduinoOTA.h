#pragma once
#include <functional>
typedef int ota_error_t;
class ArduinoOTAClass {
 public:
  void setHostname(const char* name) { (void)name; }
  void setPassword(const char* p) { (void)p; }
  void onStart(std::function<void()> f) { (void)f; }
  void onEnd(std::function<void()> f) { (void)f; }
  void onError(std::function<void(ota_error_t)> f) { (void)f; }
  void begin() {}
  void handle();
};
extern ArduinoOTAClass ArduinoOTA;
