#include "sensors.h"

#include <M5Unified.h>

#include "config.h"
#include "state.h"

static void sensorsTask(void*) {
  const TickType_t period = pdMS_TO_TICKS(1000 / SENSOR_HZ);
  TickType_t lastWake = xTaskGetTickCount();
  ImuData d;

  for (;;) {
    vTaskDelayUntil(&lastWake, period);

    M5.update();   // botones (se usarán en la fase 1b)

    // M5Unified ya corrige la orientación de los ejes del BMI270 en el StickS3.
    if (M5.Imu.update()) {
      auto data = M5.Imu.getImuData();
      d.ax = data.accel.x;  d.ay = data.accel.y;  d.az = data.accel.z;
      d.gx = data.gyro.x;   d.gy = data.gyro.y;   d.gz = data.gyro.z;
      d.samples++;
      gState.setImu(d);
    }
  }
}

void sensorsStartTask() {
  if (!M5.Imu.isEnabled()) Serial.println("[imu] ERROR: no se detecto la IMU");
  // Núcleo 1, prioridad un poco menor que la red.
  xTaskCreatePinnedToCore(sensorsTask, "sensors", 4096, nullptr, 5, nullptr, 1);
}
