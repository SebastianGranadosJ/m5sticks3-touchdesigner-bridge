// Ajustes guardados en la memoria flash del stick (sobreviven a apagarlo).
// Se configuran desde el portal Wi-Fi "S3-Setup", sin recompilar.
#pragma once
#include <Arduino.h>

struct Settings {
  String targetIp;   // IP fija de TouchDesigner; vacía = descubrimiento automático
  String name;       // nombre del stick en la red (ej. "s3stick-b8c4")
};

void settingsLoad(Settings& s);
void settingsSave(const Settings& s);
void settingsClear();
