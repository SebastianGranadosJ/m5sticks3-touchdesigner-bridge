// Project constants: ports, rates and names.
// If you want to change a "factory" setting, this is the place.
#pragma once
#include <stdint.h>

#define FW_VERSION "0.2.0"

// Prefix of every OSC address (/s3/imu/acc/x, /s3/hello, ...)
#define OSC_PREFIX "/s3"

// ---- UDP ports ----
// Two ports on the PC because in TouchDesigner the OSC In CHOP (fast data) and
// the OSC In DAT (control messages, which need the sender's IP) cannot listen
// on the same port at the same time.
constexpr uint16_t PORT_TD_DATA    = 9000;  // PC: OSC In CHOP  <- sensor data
constexpr uint16_t PORT_TD_CONTROL = 9002;  // PC: OSC In DAT   <- /s3/hello and replies
constexpr uint16_t PORT_STICK      = 9001;  // stick: listens for commands from TD

// ---- Rates ----
constexpr uint32_t SENSOR_HZ = 200;      // IMU reading
constexpr uint32_t SEND_HZ   = 100;      // sensor bundle sent to TD
constexpr uint32_t DISPLAY_HZ = 5;       // status screen redraw (does not affect sending)
constexpr uint32_t VISUAL_HZ = 30;       // screen redraw while a lock visual plays (visuals/)
constexpr uint32_t AUDIO_SEND_DIV = 2;   // audio bundle goes out every 2 cycles = 50 Hz
constexpr uint32_t SYSTEM_SEND_HZ = 2;   // system bundle (battery, temperature...): twice per second

constexpr int AUDIO_BANDS = 16;          // FFT bands

constexpr uint32_t HELLO_INTERVAL_MS = 1000;  // /s3/hello broadcast while looking for TD
constexpr uint32_t TD_TIMEOUT_MS     = 3000;  // no news from TD for this long = disconnected

// ---- Wi-Fi ----
#define PORTAL_AP_NAME "S3-Setup"     // network the stick creates when it has no saved Wi-Fi
