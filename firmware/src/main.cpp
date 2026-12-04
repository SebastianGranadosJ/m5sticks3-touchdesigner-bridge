// M5Stack StickS3 -> TouchDesigner (OSC sobre UDP)
//
// Arranque:
//   1. Inicia el hardware (M5Unified detecta el StickS3 solo).
//   2. Si KEY1 + KEY2 están presionados al encender: borra Wi-Fi y ajustes.
//   3. Conecta al Wi-Fi (o abre el portal "S3-Setup" para configurarlo).
//   4. Lanza las tareas: sensores, red y pantalla. Desde ahí todo corre solo.

#include <M5Unified.h>
#include <WiFiManager.h>

#include "audio.h"
#include "config.h"
#include "display.h"
#include "net.h"
#include "sensors.h"
#include "settings.h"
#include "state.h"

SharedState gState;
static Settings settings;

void setup() {
  auto cfg = M5.config();
  cfg.internal_mic = true;
  cfg.internal_spk = false;   // el parlante se usará en la fase 2 (comparte el códec)
  M5.begin(cfg);
  Serial.begin(115200);

  displayInit();
  displayShowMessage("Iniciando...");

  // Reset de fábrica: mantener KEY1 + KEY2 mientras se enciende.
  M5.update();
  if (M5.BtnA.isPressed() && M5.BtnB.isPressed()) {
    displayShowMessage("Borrando Wi-Fi y ajustes", "suelta los botones");
    WiFiManager wm;
    wm.resetSettings();
    settingsClear();
    delay(1500);
    ESP.restart();
  }

  settingsLoad(settings);
  Serial.printf("\n[s3] S3 Bridge v%s  nombre=%s\n", FW_VERSION, settings.name.c_str());

  netConnectWifi(settings);

  // El micrófono se inicia antes de las tareas: su arranque usa el bus I2C
  // que después será exclusivo de la tarea de sensores.
  bool micOk = audioBegin();

  sensorsStartTask();
  if (micOk) audioStartTask();
  netStartTask();
  displayStartTask();
}

void loop() {
  // Todo el trabajo está en las tareas. loop() solo descansa.
  vTaskDelay(pdMS_TO_TICKS(1000));
}
