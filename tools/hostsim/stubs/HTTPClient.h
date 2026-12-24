#pragma once
#include <vector>

#include "WString.h"
#include "WiFiClientSecure.h"
enum followRedirects_t { HTTPC_DISABLE_FOLLOW_REDIRECTS, HTTPC_STRICT_FOLLOW_REDIRECTS };
class HTTPClient {
 public:
  bool begin(WiFiClientSecure& c, const String& url) {
    (void)c;
    return url.length() > 0;
  }
  void setConnectTimeout(int ms) { (void)ms; }
  void setTimeout(unsigned ms) { (void)ms; }
  void setFollowRedirects(followRedirects_t f) { (void)f; }
  void addHeader(const String& n, const String& v) {
    (void)n;
    (void)v;
  }
  int POST(const String& payload);
  void end() {}
  static String errorToString(int code) { return String("error ") + String(code); }
};
// Simulation side
extern std::vector<std::string> gHttpPosts;
extern int gHttpNextCode;
