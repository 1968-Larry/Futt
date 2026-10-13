#pragma once
// Minimal unit test harness for the host build (no external framework, so
// the tests run anywhere a C++ compiler exists).

#include <stdio.h>
#include <string.h>

typedef void (*TestFn)();

struct TestCase {
  const char* name;
  TestFn fn;
  TestCase* next;
};

void registerTest(TestCase* test);
void reportFailure(const char* file, int line, const char* expr);
void reportFailureStr(const char* file, int line, const char* expr, const char* actual,
                      const char* expected);
void reportFailureNum(const char* file, int line, const char* expr, long long actual,
                      long long expected);

struct TestRegistrar {
  explicit TestRegistrar(TestCase* test) { registerTest(test); }
};

#define TEST(name)                                                 \
  static void test_##name();                                       \
  static TestCase testCase_##name = {#name, test_##name, nullptr}; \
  static TestRegistrar testRegistrar_##name(&testCase_##name);     \
  static void test_##name()

#define CHECK(cond)                                        \
  do {                                                     \
    if (!(cond)) reportFailure(__FILE__, __LINE__, #cond); \
  } while (0)

#define CHECK_EQ(actual, expected)                                                        \
  do {                                                                                    \
    long long a_ = (long long)(actual);                                                   \
    long long e_ = (long long)(expected);                                                 \
    if (a_ != e_) reportFailureNum(__FILE__, __LINE__, #actual " == " #expected, a_, e_); \
  } while (0)

#define CHECK_STR(actual, expected)                                           \
  do {                                                                        \
    const char* a_ = (actual);                                                \
    const char* e_ = (expected);                                              \
    if (strcmp(a_, e_) != 0)                                                  \
      reportFailureStr(__FILE__, __LINE__, #actual " == " #expected, a_, e_); \
  } while (0)
