#include "unit_role.h"

#include <ctype.h>
#include <string.h>

const char* roleChoiceName(RoleChoice choice) {
  switch (choice) {
    case RoleChoice::Auto:
      return "AUTO";
    case RoleChoice::Master:
      return "MASTER";
    case RoleChoice::Start:
      return "START";
    case RoleChoice::Split:
      return "SPLIT";
  }
  return "AUTO";
}

bool parseRoleChoice(const char* text, RoleChoice* out) {
  if (text == nullptr) return false;
  while (*text == ' ') text++;
  char word[8];
  size_t n = 0;
  while (text[n] != '\0' && text[n] != ' ') {
    if (n + 1 >= sizeof(word)) return false;
    word[n] = (char)toupper((unsigned char)text[n]);
    n++;
  }
  word[n] = '\0';
  for (size_t i = n; text[i] != '\0'; i++) {
    if (text[i] != ' ') return false;
  }
  static const RoleChoice kAll[] = {RoleChoice::Auto, RoleChoice::Master, RoleChoice::Start,
                                    RoleChoice::Split};
  for (RoleChoice c : kAll) {
    if (strcmp(word, roleChoiceName(c)) == 0) {
      *out = c;
      return true;
    }
  }
  return false;
}

Role resolveRole(RoleChoice choice, bool macIsDefaultMaster, bool splitJumper) {
  switch (choice) {
    case RoleChoice::Master:
      return Role::Finish;
    case RoleChoice::Start:
      return Role::Start;
    case RoleChoice::Split:
      return Role::Split;
    case RoleChoice::Auto:
      break;
  }
  if (macIsDefaultMaster) return Role::Finish;
  return splitJumper ? Role::Split : Role::Start;
}
