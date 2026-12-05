#pragma once
#include <functional>
#include <string>
#include <vector>

#include "sim.h"

class WiFiManagerParameter {
 public:
  explicit WiFiManagerParameter(const char* custom) { (void)custom; }
  WiFiManagerParameter(const char* id, const char* label, const char* defaultValue, int length)
      : id_(id), value_(defaultValue) {
    (void)label;
    (void)length;
  }
  const char* getID() const { return id_.c_str(); }
  const char* getValue() const { return value_.c_str(); }
  std::string id_;
  std::string value_;
};

// The setup portal: process() submits sim::portalValues once when
// sim::portalSubmit is set, as if the form had been saved.
class WiFiManager {
 public:
  void setMenu(std::vector<const char*>& menu) { (void)menu; }
  void setConfigPortalTimeout(unsigned long seconds) { (void)seconds; }
  void setHttpPort(int port) { (void)port; }
  void setConfigPortalBlocking(bool b) { (void)b; }
  void setTitle(const char* title) { (void)title; }
  void addParameter(WiFiManagerParameter* p) { params_.push_back(p); }
  void setSaveParamsCallback(std::function<void()> cb) { saveCb_ = cb; }
  bool startConfigPortal(const char* apName) {
    sim::portalApName = apName;
    return false;
  }
  bool getConfigPortalActive() { return true; }
  bool autoConnect(const char* apName) {
    (void)apName;
    return false;
  }
  bool autoConnect(const char* apName, const char* pass) {
    (void)apName;
    (void)pass;
    return false;
  }
  void process() {
    if (!sim::portalSubmit) return;
    sim::portalSubmit = false;
    for (WiFiManagerParameter* p : params_) {
      auto it = sim::portalValues.find(p->id_);
      if (it != sim::portalValues.end()) p->value_ = it->second;
    }
    if (saveCb_) saveCb_();
  }
  void startWebPortal() {}

 private:
  std::vector<WiFiManagerParameter*> params_;
  std::function<void()> saveCb_;
};
