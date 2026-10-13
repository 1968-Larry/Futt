#include "test_main.h"

static TestCase* gFirst = nullptr;
static TestCase* gLast = nullptr;
static int gFailures = 0;
static bool gCurrentFailed = false;

void registerTest(TestCase* test) {
  if (gLast == nullptr) {
    gFirst = test;
  } else {
    gLast->next = test;
  }
  gLast = test;
}

void reportFailure(const char* file, int line, const char* expr) {
  printf("  FAIL %s:%d: %s\n", file, line, expr);
  gFailures++;
  gCurrentFailed = true;
}

void reportFailureStr(const char* file, int line, const char* expr, const char* actual,
                      const char* expected) {
  printf("  FAIL %s:%d: %s\n    actual:   \"%s\"\n    expected: \"%s\"\n", file, line, expr, actual,
         expected);
  gFailures++;
  gCurrentFailed = true;
}

void reportFailureNum(const char* file, int line, const char* expr, long long actual,
                      long long expected) {
  printf("  FAIL %s:%d: %s\n    actual:   %lld\n    expected: %lld\n", file, line, expr, actual,
         expected);
  gFailures++;
  gCurrentFailed = true;
}

int main() {
  int run = 0;
  int failedTests = 0;
  for (TestCase* t = gFirst; t != nullptr; t = t->next) {
    gCurrentFailed = false;
    t->fn();
    run++;
    if (gCurrentFailed) {
      failedTests++;
      printf("[FAIL] %s\n", t->name);
    }
  }
  printf("%d tests, %d failed, %d failed checks\n", run, failedTests, gFailures);
  return failedTests == 0 ? 0 : 1;
}
