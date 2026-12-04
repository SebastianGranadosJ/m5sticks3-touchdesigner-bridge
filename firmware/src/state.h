// "Estado compartido": la última lectura de cada cosa.
//
// Cada tarea escribe su parte y las demás leen una COPIA. La copia se hace
// dentro de una sección crítica muy corta (unos pocos microsegundos), así
// ninguna tarea se queda esperando a otra y nunca se leen datos a medias
// (por ejemplo, el X de una lectura con el Y de la siguiente).
#pragma once
#include <Arduino.h>

struct ImuData {
  float ax = 0, ay = 0, az = 0;   // acelerómetro, en g (1 g = gravedad)
  float gx = 0, gy = 0, gz = 0;   // giroscopio, en grados/segundo
  uint32_t samples = 0;           // contador de lecturas (sirve para medir Hz)
};

struct NetStatus {
  bool     wifi = false;          // conectado a la red
  uint32_t ip = 0;                // IP del stick
  bool     td = false;            // TouchDesigner respondió hace poco
  uint32_t tdIp = 0;              // IP de TouchDesigner (0 = desconocida)
  bool     manualTarget = false;  // la IP de TD se fijó a mano en el portal
  float    sendHz = 0;            // bundles enviados por segundo (medido)
  int8_t   rssi = 0;              // señal Wi-Fi en dBm
};

class SharedState {
 public:
  void setImu(const ImuData& d)   { portENTER_CRITICAL(&mux_); imu_ = d; portEXIT_CRITICAL(&mux_); }
  ImuData imu()                   { portENTER_CRITICAL(&mux_); ImuData d = imu_; portEXIT_CRITICAL(&mux_); return d; }

  void setNet(const NetStatus& n) { portENTER_CRITICAL(&mux_); net_ = n; portEXIT_CRITICAL(&mux_); }
  NetStatus net()                 { portENTER_CRITICAL(&mux_); NetStatus n = net_; portEXIT_CRITICAL(&mux_); return n; }

 private:
  portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  ImuData imu_;
  NetStatus net_;
};

extern SharedState gState;
