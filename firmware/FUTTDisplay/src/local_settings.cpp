#include "local_settings.h"

#include <Preferences.h>

#include "../display_config.h"

LocalSettings gLocal = {
    80, 2, dcfg::kDefaultMasterBaud, true, false, dcfg::kDefaultPassword, dcfg::kDefaultPassword};

static const char* kNamespace = "display";

void localSettingsLoad() {
  Preferences prefs;
  prefs.begin(kNamespace, true);
  gLocal.brightness = prefs.getInt("brightness", 80);
  gLocal.rotation = prefs.getInt("rotation", 2);
  gLocal.masterBaud = prefs.getLong("baud", dcfg::kDefaultMasterBaud);
  gLocal.showFlagged = prefs.getBool("showflagged", true);
  gLocal.showRunning = prefs.getBool("showrunning", false);
  gLocal.apPassword = prefs.getString("appass", dcfg::kDefaultPassword);
  gLocal.otaPassword = prefs.getString("otapass", dcfg::kDefaultPassword);
  prefs.end();
  if (!localValidApPassword(gLocal.apPassword)) gLocal.apPassword = dcfg::kDefaultPassword;
  if (gLocal.otaPassword.length() == 0) gLocal.otaPassword = dcfg::kDefaultPassword;
}

void localSettingsSave() {
  Preferences prefs;
  prefs.begin(kNamespace, false);
  prefs.putInt("brightness", gLocal.brightness);
  prefs.putInt("rotation", gLocal.rotation);
  prefs.putLong("baud", gLocal.masterBaud);
  prefs.putBool("showflagged", gLocal.showFlagged);
  prefs.putBool("showrunning", gLocal.showRunning);
  prefs.putString("appass", gLocal.apPassword);
  prefs.putString("otapass", gLocal.otaPassword);
  prefs.end();
}

bool localValidApPassword(const String& password) {
  return password.length() >= 8 && password.length() <= 63;
}
