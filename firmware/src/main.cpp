// M5Stack StickS3 -> TouchDesigner (OSC over UDP)
//
// Boot sequence:
//   1. Start the hardware (M5Unified detects the StickS3 by itself).
//   2. If KEY1 + KEY2 are held at power-on: erase Wi-Fi and settings.
//   3. Connect to Wi-Fi (or open the "S3-Setup" portal to configure it).
//   4. Launch the tasks: sensors, audio, network and screen. From then on
//      everything runs on its own.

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
  cfg.internal_spk = false;   // the speaker will be used in phase 2 (it shares the codec)
  M5.begin(cfg);
  Serial.begin(115200);

  displayInit();
  displayShowMessage("Starting...");

  // Factory reset: hold KEY1 + KEY2 while powering on.
  M5.update();
  if (M5.BtnA.isPressed() && M5.BtnB.isPressed()) {
    displayShowMessage("Erasing Wi-Fi and settings", "release the buttons");
    WiFiManager wm;
    wm.resetSettings();
    settingsClear();
    delay(1500);
    ESP.restart();
  }

  settingsLoad(settings);
  Serial.printf("\n[s3] S3 Bridge v%s  name=%s\n", FW_VERSION, settings.name.c_str());

  netConnectWifi(settings);

  // The microphone starts before the tasks: its startup uses the I2C bus,
  // which afterwards belongs exclusively to the sensor task.
  bool micOk = audioBegin();

  sensorsStartTask();
  if (micOk) audioStartTask();
  netStartTask();
  displayStartTask();
}

void loop() {
  // All the work happens in the tasks. loop() just rests.
  vTaskDelay(pdMS_TO_TICKS(1000));
}
