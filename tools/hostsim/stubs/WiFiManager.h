#pragma once
#include <vector>
class WiFiManager {
 public:
  void setMenu(std::vector<const char*>& menu) { (void)menu; }
  void setConfigPortalTimeout(unsigned long seconds) { (void)seconds; }
  void setHttpPort(int port) { (void)port; }
  void setConfigPortalBlocking(bool b) { (void)b; }
  bool autoConnect(const char* apName) { (void)apName; return false; }
  bool autoConnect(const char* apName, const char* pass) { (void)apName; (void)pass; return false; }
  void process() {}
  void startWebPortal() {}
};
