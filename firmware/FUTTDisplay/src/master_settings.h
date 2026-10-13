#pragma once
// The display's copy of the master's settings (docs/display-api.md, section
// 5). The display remembers what the user set on its web page and makes
// sure the master runs those values: after the master starts (RDY,MASTER)
// it reads the master's settings and sends only the ones that differ.
//
// The table below only gives each setting a type and a group for the web
// page. The master checks ranges and answers with ACK OK/ERR.

#include <Arduino.h>

enum class SettingKind : uint8_t { Integer, Decimal, Choice };

int msCount();
const char* msName(int index);
const char* msGroup(int index);
SettingKind msKind(int index);
const char* msChoices(int index);  // "A|B|C" for Choice settings, else ""

int msIndex(const String& name);  // -1 if unknown

const String& msValue(int index);

// Normalizes and stores a value (and saves it). Returns the stored text.
String msStore(int index, const String& raw);

// The text the master would print in its CFG dump for this value: two
// decimals for decimals, upper case for choices.
String msNormalize(int index, const String& raw);

// Result of the last SET for this setting, for the web page.
void msSetAck(int index, bool ok, const String& message);
bool msAckFailed(int index);
const String& msAckMessage(int index);

void msLoad();
