#include "display.h"

#include <M5Unified.h>
#include <WiFi.h>

#include "config.h"
#include "state.h"

// Dibujamos en un "sprite" (imagen en memoria) y lo copiamos de una vez a la
// pantalla: así no hay parpadeo.
static M5Canvas canvas(&M5.Display);

static const uint16_t COL_BG    = TFT_BLACK;
static const uint16_t COL_TEXT  = TFT_WHITE;
static const uint16_t COL_DIM   = 0x8410;   // gris
static const uint16_t COL_OK    = TFT_GREEN;
static const uint16_t COL_WARN  = TFT_ORANGE;
static const uint16_t COL_TITLE = 0x05FF;   // azul claro
static const uint16_t COL_BAT_OK  = TFT_GREEN;
static const uint16_t COL_BAT_MID = TFT_YELLOW;
static const uint16_t COL_BAT_LOW = TFT_RED;

void displayInit() {
  M5.Display.setRotation(1);       // horizontal: 240 x 135
  M5.Display.setBrightness(120);
  canvas.setColorDepth(16);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  canvas.setTextDatum(top_left);
}

// Ícono de batería tipo celular. (x, y) = esquina superior izquierda del cuerpo.
static void drawBattery(int x, int y, const SystemData& sys) {
  const int w = 26, h = 13;
  uint16_t col = sys.batPct > 50 ? COL_BAT_OK : (sys.batPct > 20 ? COL_BAT_MID : COL_BAT_LOW);
  // Con poca batería y sin cable, el ícono parpadea (2 veces por segundo)
  bool blinkOff = sys.batPct <= 10 && !sys.usb && (millis() / 500) % 2;

  canvas.drawRoundRect(x, y, w, h, 2, COL_TEXT);           // cuerpo
  canvas.fillRect(x + w, y + 4, 2, h - 8, COL_TEXT);       // "botón" del polo positivo
  int fillW = (w - 4) * sys.batPct / 100;
  if (fillW < 1 && sys.batPct > 0) fillW = 1;
  if (!blinkOff) canvas.fillRect(x + 2, y + 2, fillW, h - 4, col);

  if (sys.charging) {                                      // rayo de carga
    int cx = x + w / 2, cy = y + h / 2;
    canvas.fillTriangle(cx + 2, y + 1, cx - 4, cy + 1, cx + 1, cy + 1, COL_TEXT);
    canvas.fillTriangle(cx - 2, y + h - 2, cx + 4, cy - 1, cx - 1, cy - 1, COL_TEXT);
  }

  // Porcentaje a la izquierda del ícono
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(sys.usb && !sys.charging && sys.batPct >= 95 ? COL_BAT_OK : COL_TEXT);
  canvas.drawRightString(String(sys.batPct) + "%", x - 4, y - 1);
}

static void header() {
  canvas.fillSprite(COL_BG);
  canvas.setFont(&fonts::FreeSansBold9pt7b);
  canvas.setTextColor(COL_TITLE);
  canvas.drawString("S3 Bridge", 6, 4);
  int titleW = canvas.textWidth("S3 Bridge");
  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(COL_DIM);
  canvas.drawString("v" FW_VERSION, 6 + titleW + 5, 10);

  SystemData sys = gState.system();
  if (sys.valid) drawBattery(canvas.width() - 6 - 2 - 26, 5, sys);
}

void displayShowMessage(const char* line1, const char* line2) {
  header();
  canvas.setFont(&fonts::FreeSans9pt7b);
  canvas.setTextColor(COL_TEXT);
  canvas.drawString(line1, 6, 45);
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(COL_DIM);
  canvas.drawString(line2, 6, 75);
  canvas.pushSprite(0, 0);
}

void displayShowPortal(const char* apName) {
  header();
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(COL_WARN);
  canvas.drawString("Configura el Wi-Fi:", 6, 32);
  canvas.setTextColor(COL_TEXT);
  canvas.drawString("1. Conectate a la red:", 6, 54);
  canvas.setFont(&fonts::FreeSansBold9pt7b);
  canvas.drawString(apName, 20, 72);
  canvas.setFont(&fonts::Font2);
  canvas.drawString("2. Abre 192.168.4.1", 6, 98);
  canvas.pushSprite(0, 0);
}

static void drawStatus() {
  NetStatus n = gState.net();
  SensorData s = gState.sensors();

  header();
  canvas.setFont(&fonts::Font2);

  int y = 30;
  canvas.setTextColor(COL_DIM);
  canvas.drawString("IP", 6, y);
  canvas.setTextColor(n.wifi ? COL_TEXT : COL_WARN);
  canvas.drawString(n.wifi ? IPAddress(n.ip).toString() : String("sin Wi-Fi"), 40, y);
  canvas.setTextColor(COL_DIM);
  canvas.drawRightString(String(n.rssi) + " dBm", canvas.width() - 6, y);

  y += 20;
  canvas.setTextColor(COL_DIM);
  canvas.drawString("TD", 6, y);
  if (n.td) {
    canvas.setTextColor(COL_OK);
    canvas.drawString(IPAddress(n.tdIp).toString() + (n.manualTarget ? " (fija)" : ""), 40, y);
  } else {
    canvas.setTextColor(COL_WARN);
    canvas.drawString(n.manualTarget ? "esperando a TD..." : "buscando...", 40, y);
  }

  y += 20;
  canvas.setTextColor(COL_DIM);
  canvas.drawString("Envio", 6, y);
  canvas.setTextColor(COL_TEXT);
  canvas.drawString(String(n.sendHz, 0) + " Hz", 50, y);
  SystemData sys = gState.system();
  if (sys.valid) {
    canvas.setTextColor(COL_DIM);
    canvas.drawRightString(String(sys.tempC, 0) + " C", canvas.width() - 6, y);
  }

  // Orientación, para ver que la fusión responde
  y += 26;
  char buf[48];
  AudioData a = gState.audio();
  bool yawJustZeroed = s.yawZeroedMs != 0 && millis() - s.yawZeroedMs < 2500;
  if (a.calibrating) {
    canvas.setTextColor(COL_WARN);
    canvas.drawString(yawJustZeroed ? "Yaw = 0 | mic: silencio..." : "Mic: calibrando silencio...", 6, y);
  } else if (a.calibratedMs != 0 && millis() - a.calibratedMs < 1500) {
    canvas.setTextColor(COL_OK);
    canvas.drawString("Mic calibrado", 6, y);
  } else if (millis() - s.yawZeroedMs < 1500 && s.yawZeroedMs != 0) {
    canvas.setTextColor(COL_OK);
    canvas.drawString("Yaw = 0  (nuevo frente)", 6, y);
  } else {
    canvas.setTextColor(COL_DIM);
    snprintf(buf, sizeof(buf), "P %+4.0f  R %+4.0f  Y %+4.0f", s.pitch, s.roll, s.yaw);
    canvas.drawString(buf, 6, y);
  }

  canvas.pushSprite(0, 0);
}

static void displayTask(void*) {
  const TickType_t period = pdMS_TO_TICKS(1000 / DISPLAY_HZ);
  TickType_t lastWake = xTaskGetTickCount();
  uint32_t worstUs = 0, frames = 0;
  for (;;) {
    vTaskDelayUntil(&lastWake, period);
    uint32_t t0 = micros();
    drawStatus();
    uint32_t dt = micros() - t0;
    if (dt > worstUs) worstUs = dt;
    // Cada 30 s, por el USB: cuánto tarda el redibujo más lento (diagnóstico)
    if (++frames % (30 * DISPLAY_HZ) == 0) {
      Serial.printf("[disp] redibujo mas lento: %.1f ms\n", worstUs / 1000.0f);
      worstUs = 0;
    }
  }
}

void displayStartTask() {
  // Núcleo 0 (el del Wi-Fi) con prioridad mínima: solo usa el tiempo que sobra.
  xTaskCreatePinnedToCore(displayTask, "display", 6144, nullptr, 1, nullptr, 0);
}
