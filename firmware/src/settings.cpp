#include "settings.h"
#include <Preferences.h>
#include <WiFi.h>

static const char* NS = "s3bridge";

// Default name built from the last 4 hex digits of the MAC: "s3stick-b8c4"
static String defaultName() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char buf[16];
  snprintf(buf, sizeof(buf), "s3stick-%02x%02x", mac[4], mac[5]);
  return String(buf);
}

void settingsLoad(Settings& s) {
  Preferences p;
  p.begin(NS, true);
  s.targetIp = p.getString("target", "");
  s.name = p.getString("name", "");
  p.end();
  s.targetIp.trim();
  if (s.name.isEmpty()) s.name = defaultName();
}

void settingsSave(const Settings& s) {
  Preferences p;
  p.begin(NS, false);
  p.putString("target", s.targetIp);
  p.putString("name", s.name);
  p.end();
}

void settingsClear() {
  Preferences p;
  p.begin(NS, false);
  p.clear();
  p.end();
}
