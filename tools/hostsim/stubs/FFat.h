#pragma once
#include <map>
#include <string>

#include "WString.h"
class File {
 public:
  File() {}
  File(std::string* data, bool write) : data_(data), write_(write) {}
  explicit operator bool() const { return data_ != nullptr; }
  int available() { return data_ && !write_ ? (int)(data_->size() - pos_) : 0; }
  String readStringUntil(char term) {
    size_t end = data_->find(term, pos_);
    std::string out =
        data_->substr(pos_, end == std::string::npos ? std::string::npos : end - pos_);
    pos_ = end == std::string::npos ? data_->size() : end + 1;
    return String(out);
  }
  size_t println(const String& s) {
    *data_ += s.str() + "\n";
    return s.length() + 1;
  }
  bool seek(uint32_t pos) {
    if (pos > data_->size()) return false;
    pos_ = pos;
    return true;
  }
  size_t position() { return pos_; }
  void close() {}

 private:
  std::string* data_ = nullptr;
  bool write_ = false;
  size_t pos_ = 0;
};
class FFatFS {
 public:
  bool begin(bool formatOnFail) {
    (void)formatOnFail;
    return mounted;
  }
  bool exists(const char* path) { return files.count(path) > 0; }
  File open(const char* path, const char* mode) {
    if (mode[0] == 'r') {
      if (!exists(path)) return File();
      return File(&files[path], false);
    }
    return File(&files[path], true);
  }
  bool remove(const char* path) { return files.erase(path) > 0; }
  std::map<std::string, std::string> files;
  bool mounted = true;
};
extern FFatFS FFat;
