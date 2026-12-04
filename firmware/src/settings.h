// Settings stored in the stick's flash memory (they survive power-off).
// They are set from the "S3-Setup" Wi-Fi portal, no recompiling needed.
#pragma once
#include <Arduino.h>

struct Settings {
  String targetIp;   // fixed TouchDesigner IP; empty = automatic discovery
  String name;       // stick name on the network (e.g. "s3stick-b8c4")
};

void settingsLoad(Settings& s);
void settingsSave(const Settings& s);
void settingsClear();
