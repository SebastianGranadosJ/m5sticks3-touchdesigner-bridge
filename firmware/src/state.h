// "Estado compartido": la última lectura de cada cosa.
//
// Cada tarea escribe su parte y las demás leen una COPIA. La copia se hace
// dentro de una sección crítica muy corta (unos pocos microsegundos), así
// ninguna tarea se queda esperando a otra y nunca se leen datos a medias
// (por ejemplo, el X de una lectura con el Y de la siguiente).
#pragma once
#include <Arduino.h>

#include "config.h"

// Estado de un botón. Los eventos son contadores que solo suben: en TD se
// detecta el evento cuando el número cambia (no se pierde aunque se pierda
// un paquete).
struct ButtonData {
  bool pressed = false;     // presionado ahora mismo
  bool holding = false;     // presionado más tiempo que el umbral de "mantener"
  uint32_t presses = 0;     // cada vez que se presiona (inmediato)
  uint32_t clicks = 0;      // clic simple (se decide al terminar la espera de doble clic)
  uint32_t dclicks = 0;     // doble clic
  uint32_t holds = 0;       // cada vez que se llega al umbral de "mantener"
};

struct SensorData {
  // IMU (giroscopio ya sin sesgo)
  float ax = 0, ay = 0, az = 0;     // acelerómetro, en g
  float gx = 0, gy = 0, gz = 0;     // giroscopio, en °/s
  float lx = 0, ly = 0, lz = 0;     // aceleración lineal (sin gravedad), en g

  // Orientación (fusión Madgwick)
  float qw = 1, qx = 0, qy = 0, qz = 0;   // cuaternión, con el yaw re-centrado
  float roll = 0, pitch = 0, yaw = 0;     // grados

  // Eventos de movimiento
  float energy = 0;
  bool still = false;
  bool shaking = false;
  uint32_t taps = 0;
  uint32_t shakes = 0;

  // Botones: [0] = KEY1 (BtnA, frontal), [1] = KEY2 (BtnB, lateral)
  ButtonData btn[2];

  uint32_t samples = 0;         // lecturas de IMU procesadas
  uint32_t yawZeroedMs = 0;     // cuándo se re-centró el yaw (para avisar en pantalla)
};

struct AudioData {
  float rms = 0;                  // nivel RMS, 0..1 (1 = escala completa)
  float peak = 0;                 // pico, 0..1
  float db = -120;                // nivel RMS en dBFS (0 = máximo)
  float level = 0;                // nivel general 0..1 (0 = ruido ambiental calibrado)
  bool calibrating = false;       // midiendo el ruido ambiental
  uint32_t calibratedMs = 0;      // cuándo terminó la última calibración
  float bands[AUDIO_BANDS] = {};  // bandas de frecuencia, 0..1
  uint32_t beats = 0;             // contador de golpes de bajo
  uint32_t frames = 0;            // bloques procesados (sirve para saber si el mic vive)
};

// Datos del sistema (se leen una vez por segundo)
struct SystemData {
  bool  valid = false;            // ya hubo al menos una lectura
  float batVolt = 0;              // voltaje de la batería (V), suavizado
  int   batPct = 0;               // 0..100, estimado con la curva de una batería de litio
  bool  charging = false;         // el cargador está cargando
  bool  usb = false;              // hay cable USB (alimentación externa)
  float tempC = 0;                // temperatura interna del chip (°C)
};

struct NetStatus {
  bool     wifi = false;          // conectado a la red
  uint32_t ip = 0;                // IP del stick
  bool     td = false;            // TouchDesigner respondió hace poco
  uint32_t tdIp = 0;              // IP de TouchDesigner (0 = desconocida)
  bool     manualTarget = false;  // la IP de TD se fijó a mano en el portal
  float    sendHz = 0;            // bundles enviados por segundo (medido)
  int8_t   rssi = 0;              // señal Wi-Fi en dBm
  uint32_t txErrors = 0;          // envíos fallidos desde el arranque (UDP sin memoria, etc.)
  float    maxGapMs = 0;          // mayor separación entre dos envíos en el último segundo
};

class SharedState {
 public:
  void setSensors(const SensorData& d) { portENTER_CRITICAL(&mux_); sensors_ = d; portEXIT_CRITICAL(&mux_); }
  SensorData sensors()                 { portENTER_CRITICAL(&mux_); SensorData d = sensors_; portEXIT_CRITICAL(&mux_); return d; }

  void setAudio(const AudioData& a)    { portENTER_CRITICAL(&mux_); audio_ = a; portEXIT_CRITICAL(&mux_); }
  AudioData audio()                    { portENTER_CRITICAL(&mux_); AudioData a = audio_; portEXIT_CRITICAL(&mux_); return a; }

  void setNet(const NetStatus& n)      { portENTER_CRITICAL(&mux_); net_ = n; portEXIT_CRITICAL(&mux_); }
  NetStatus net()                      { portENTER_CRITICAL(&mux_); NetStatus n = net_; portEXIT_CRITICAL(&mux_); return n; }

  void setSystem(const SystemData& s)  { portENTER_CRITICAL(&mux_); sys_ = s; portEXIT_CRITICAL(&mux_); }
  SystemData system()                  { portENTER_CRITICAL(&mux_); SystemData s = sys_; portEXIT_CRITICAL(&mux_); return s; }

  // Pedidos de otras tareas a la tarea de sensores (ej. TD pide re-centrar el yaw)
  void requestYawZero()                { yawZeroReq_ = true; }
  bool takeYawZeroRequest()            { bool r = yawZeroReq_; yawZeroReq_ = false; return r; }
  void requestMicCalibrate()           { micCalReq_ = true; }
  bool takeMicCalibrateRequest()       { bool r = micCalReq_; micCalReq_ = false; return r; }

 private:
  portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  SensorData sensors_;
  AudioData audio_;
  NetStatus net_;
  SystemData sys_;
  volatile bool yawZeroReq_ = false;
  volatile bool micCalReq_ = false;
};

extern SharedState gState;
