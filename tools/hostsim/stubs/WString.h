#pragma once
// Host stand-in for the Arduino String class (the subset the firmware uses).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>

class String {
 public:
  String() {}
  String(const char* s) : s_(s ? s : "") {}
  String(const std::string& s) : s_(s) {}
  String(char c) : s_(1, c) {}
  String(int v) : s_(std::to_string(v)) {}
  String(unsigned int v) : s_(std::to_string(v)) {}
  String(long v) : s_(std::to_string(v)) {}
  String(unsigned long v) : s_(std::to_string(v)) {}
  String(long long v) : s_(std::to_string(v)) {}
  String(unsigned long long v) : s_(std::to_string(v)) {}
  String(float v, unsigned int decimals = 2) { fmt(v, decimals); }
  String(double v, unsigned int decimals = 2) { fmt(v, decimals); }

  unsigned int length() const { return (unsigned int)s_.size(); }
  bool isEmpty() const { return s_.empty(); }
  const char* c_str() const { return s_.c_str(); }
  bool reserve(unsigned int n) {
    s_.reserve(n);
    return true;
  }
  char charAt(unsigned int i) const { return i < s_.size() ? s_[i] : 0; }
  char operator[](unsigned int i) const { return charAt(i); }

  int indexOf(char c, unsigned int from = 0) const { return pos(s_.find(c, from)); }
  int indexOf(const String& t, unsigned int from = 0) const { return pos(s_.find(t.s_, from)); }
  int lastIndexOf(char c) const { return pos(s_.rfind(c)); }
  String substring(unsigned int from) const {
    return from >= s_.size() ? String() : String(s_.substr(from));
  }
  String substring(unsigned int from, unsigned int to) const {
    if (from > to) {
      unsigned int t = from;
      from = to;
      to = t;
    }
    if (from >= s_.size()) return String();
    if (to > s_.size()) to = (unsigned int)s_.size();
    return String(s_.substr(from, to - from));
  }
  bool startsWith(const String& p) const { return s_.compare(0, p.s_.size(), p.s_) == 0; }
  bool endsWith(const String& p) const {
    return s_.size() >= p.s_.size() && s_.compare(s_.size() - p.s_.size(), p.s_.size(), p.s_) == 0;
  }
  void trim() {
    size_t a = s_.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) {
      s_.clear();
      return;
    }
    size_t b = s_.find_last_not_of(" \t\r\n");
    s_ = s_.substr(a, b - a + 1);
  }
  long toInt() const { return atol(s_.c_str()); }
  float toFloat() const { return (float)atof(s_.c_str()); }
  void toUpperCase() {
    for (char& c : s_) {
      if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    }
  }
  void replace(const String& from, const String& to) {
    if (from.s_.empty()) return;
    size_t p = 0;
    while ((p = s_.find(from.s_, p)) != std::string::npos) {
      s_.replace(p, from.s_.size(), to.s_);
      p += to.s_.size();
    }
  }
  void remove(unsigned int index) {
    if (index < s_.size()) s_.erase(index);
  }
  void remove(unsigned int index, unsigned int count) {
    if (index < s_.size()) s_.erase(index, count);
  }

  String& operator+=(const String& o) {
    s_ += o.s_;
    return *this;
  }
  String& operator+=(const char* o) {
    s_ += o;
    return *this;
  }
  String& operator+=(char c) {
    s_ += c;
    return *this;
  }
  bool operator==(const String& o) const { return s_ == o.s_; }
  bool operator==(const char* o) const { return s_ == o; }
  bool operator!=(const String& o) const { return s_ != o.s_; }
  bool operator!=(const char* o) const { return s_ != o; }

  const std::string& str() const { return s_; }

 private:
  static int pos(size_t p) { return p == std::string::npos ? -1 : (int)p; }
  void fmt(double v, unsigned int d) {
    char buf[40];
    snprintf(buf, sizeof(buf), "%.*f", (int)d, v);
    s_ = buf;
  }
  std::string s_;
};

inline String operator+(const String& a, const String& b) {
  return String(a.str() + b.str());
}
inline String operator+(const String& a, const char* b) {
  return String(a.str() + b);
}
inline String operator+(const char* a, const String& b) {
  return String(std::string(a) + b.str());
}
inline String operator+(const String& a, char b) {
  return String(a.str() + b);
}

inline bool isDigit(char c) {
  return c >= '0' && c <= '9';
}

inline char* dtostrf(double v, signed char width, unsigned char prec, char* out) {
  sprintf(out, "%*.*f", width, prec, v);
  return out;
}
