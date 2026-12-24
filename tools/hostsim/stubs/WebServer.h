#pragma once
#include <functional>
#include <map>
#include <string>

#include "WString.h"
enum HTTPMethod { HTTP_ANY, HTTP_GET, HTTP_POST };
#define CONTENT_LENGTH_UNKNOWN ((size_t) - 1)
class WebServer;
extern WebServer* gLastWebServer;  // simulation: the server the firmware created
class WebServer {
 public:
  explicit WebServer(int port) {
    (void)port;
    gLastWebServer = this;
  }
  void on(const char* uri, HTTPMethod m, std::function<void()> fn) {
    (void)m;
    routes[uri] = fn;
  }
  void begin() {}
  void handleClient() {}
  bool hasArg(const String& n) { return args.count(n.str()) > 0; }
  String arg(const String& n) { return args.count(n.str()) ? String(args[n.str()]) : String(); }
  void send(int code, const char* type = "", const String& body = String()) {
    (void)type;
    status = code;
    response = body.str();
  }
  void sendHeader(const String& n, const String& v) { headers[n.str()] = v.str(); }
  void setContentLength(size_t n) { (void)n; }
  void sendContent(const String& s) { response += s.str(); }
  void sendContent(const char* s) { response += s; }
  // Simulation side
  bool request(const std::string& uri, const std::map<std::string, std::string>& a) {
    args = a;
    response.clear();
    headers.clear();
    status = 0;
    auto it = routes.find(uri);
    if (it == routes.end()) return false;
    it->second();
    return true;
  }
  std::map<std::string, std::function<void()>> routes;
  std::map<std::string, std::string> args, headers;
  std::string response;
  int status = 0;
};
