#pragma once
// A heap-allocated table whose capacity can change at runtime (the MAX*
// settings). Entries are kept in insertion order, oldest first.

#include <stddef.h>

#include <new>

template <typename T>
class DynArray {
 public:
  DynArray() : items_(nullptr), capacity_(0), count_(0) {}
  ~DynArray() { delete[] items_; }

  // Changes capacity. When shrinking below the current count the oldest
  // entries are dropped and the newest ones kept. Returns false if the
  // allocation failed (the old contents are then left untouched).
  bool resize(int newCapacity) {
    if (newCapacity < 1) newCapacity = 1;
    if (newCapacity == capacity_ && items_ != nullptr) return true;
    T* fresh = new (std::nothrow) T[newCapacity];
    if (fresh == nullptr) return false;
    int keep = count_ < newCapacity ? count_ : newCapacity;
    int first = count_ - keep;
    for (int i = 0; i < keep; i++) fresh[i] = items_[first + i];
    delete[] items_;
    items_ = fresh;
    capacity_ = newCapacity;
    count_ = keep;
    return true;
  }

  int count() const { return count_; }
  int capacity() const { return capacity_; }
  bool full() const { return count_ >= capacity_; }
  T& operator[](int i) { return items_[i]; }
  const T& operator[](int i) const { return items_[i]; }

  // Appends, dropping the oldest entry first if full. Returns the new
  // entry's index.
  int pushDropOldest(const T& item) {
    if (count_ >= capacity_) removeAt(0);
    items_[count_] = item;
    return count_++;
  }

  // Inserts at index (0..count). The caller must make room first.
  void insertAt(int index, const T& item) {
    for (int i = count_; i > index; i--) items_[i] = items_[i - 1];
    items_[index] = item;
    count_++;
  }

  bool append(const T& item) {
    if (count_ >= capacity_) return false;
    items_[count_++] = item;
    return true;
  }

  void removeAt(int index) {
    if (index < 0 || index >= count_) return;
    for (int i = index + 1; i < count_; i++) items_[i - 1] = items_[i];
    count_--;
  }

  void clear() { count_ = 0; }

 private:
  DynArray(const DynArray&);
  DynArray& operator=(const DynArray&);

  T* items_;
  int capacity_;
  int count_;
};
