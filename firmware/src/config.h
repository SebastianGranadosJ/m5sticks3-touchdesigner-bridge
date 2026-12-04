// Constantes del proyecto: puertos, frecuencias y nombres.
// Si quieres cambiar algo "de fábrica", es aquí.
#pragma once
#include <stdint.h>

#define FW_VERSION "0.1.0"

// Prefijo de todas las direcciones OSC (/s3/imu/acc/x, /s3/hello, ...)
#define OSC_PREFIX "/s3"

// ---- Puertos UDP ----
// Dos puertos en el PC porque en TouchDesigner el OSC In CHOP (datos rápidos)
// y el OSC In DAT (mensajes de control con la IP de quien envía) no pueden
// escuchar el mismo puerto a la vez.
constexpr uint16_t PORT_TD_DATA    = 9000;  // PC: OSC In CHOP  <- datos de sensores
constexpr uint16_t PORT_TD_CONTROL = 9002;  // PC: OSC In DAT   <- /s3/hello y respuestas
constexpr uint16_t PORT_STICK      = 9001;  // stick: escucha comandos de TD

// ---- Frecuencias ----
constexpr uint32_t SENSOR_HZ = 200;   // lectura de la IMU
constexpr uint32_t SEND_HZ   = 100;   // envío del bundle OSC a TD
constexpr uint32_t DISPLAY_HZ = 5;    // redibujo de pantalla (no afecta el envío)
constexpr uint32_t AUDIO_SEND_DIV = 2; // el bundle de audio sale cada 2 ciclos = 50 Hz
constexpr uint32_t SYSTEM_SEND_HZ = 2;  // bundle del sistema (batería, temperatura...): 2 veces por segundo

constexpr int AUDIO_BANDS = 16;       // bandas de la FFT

constexpr uint32_t HELLO_INTERVAL_MS = 1000;  // broadcast de /s3/hello mientras busca a TD
constexpr uint32_t TD_TIMEOUT_MS     = 3000;  // sin noticias de TD en este tiempo = desconectado

// ---- Wi-Fi ----
#define PORTAL_AP_NAME "S3-Setup"     // red que crea el stick si no tiene Wi-Fi guardado
