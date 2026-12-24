#pragma once
#include <stddef.h>
#include <stdint.h>

#include <string>

#include "WString.h"
class Preferences {
 public:
  bool begin(const char* name, bool readOnly = false, const char* partition = nullptr);
  void end() {}
  bool clear();
  size_t getBytesLength(const char* key);
  size_t getBytes(const char* key, void* buf, size_t maxLen);
  size_t putBytes(const char* key, const void* value, size_t len);
  int32_t getInt(const char* key, int32_t def = 0) { return (int32_t)getNum(key, def); }
  size_t putInt(const char* key, int32_t v) { return putNum(key, v); }
  long getLong(const char* key, long def = 0) { return (long)getNum(key, def); }
  size_t putLong(const char* key, long v) { return putNum(key, v); }
  uint32_t getULong(const char* key, uint32_t def = 0) { return (uint32_t)getNum(key, def); }
  size_t putULong(const char* key, uint32_t v) { return putNum(key, v); }
  bool getBool(const char* key, bool def = false) { return getNum(key, def) != 0; }
  size_t putBool(const char* key, bool v) { return putNum(key, v ? 1 : 0); }
  String getString(const char* key, const String& def = String());
  size_t putString(const char* key, const String& v);

 private:
  long long getNum(const char* key, long long def);
  size_t putNum(const char* key, long long v);
  std::string full(const char* key) const { return ns_ + "/" + key; }
  std::string ns_;
  bool readOnly_ = false;
};
