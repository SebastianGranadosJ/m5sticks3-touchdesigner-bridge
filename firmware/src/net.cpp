#include "net.h"

#include <M5Unified.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <WiFiUdp.h>

#include "config.h"
#include "display.h"
#include "osc.h"
#include "state.h"

// ---------------------------------------------------------------- Wi-Fi + portal

static Settings* gSettings = nullptr;
static WiFiManagerParameter* gTargetParam = nullptr;

void netConnectWifi(Settings& settings) {
  gSettings = &settings;

  WiFi.mode(WIFI_STA);
  WiFi.setHostname(settings.name.c_str());

  WiFiManager wm;
  wm.setDebugOutput(true);   // mensajes del portal por el USB (pio device monitor)
  wm.setTitle("S3 Bridge");

  // Campo extra en el portal: IP fija de TouchDesigner (opcional)
  static WiFiManagerParameter targetParam(
      "target", "IP de TouchDesigner (vacio = automatico)", settings.targetIp.c_str(), 40);
  gTargetParam = &targetParam;
  wm.addParameter(&targetParam);

  wm.setSaveParamsCallback([]() {
    gSettings->targetIp = String(gTargetParam->getValue());
    gSettings->targetIp.trim();
    settingsSave(*gSettings);
  });
  wm.setAPCallback([](WiFiManager*) { displayShowPortal(PORTAL_AP_NAME); });

  displayShowMessage("Conectando Wi-Fi...", WiFi.SSID().c_str());

  // autoConnect: usa la red guardada; si no puede, abre el portal y espera.
  if (!wm.autoConnect(PORTAL_AP_NAME)) {
    displayShowMessage("Wi-Fi fallo", "reiniciando...");
    delay(2000);
    ESP.restart();
  }

  // Muy importante para la latencia: por defecto el Wi-Fi "duerme" entre
  // paquetes para ahorrar batería, y eso mete retrasos de 100 ms o más.
  WiFi.setSleep(false);
  Serial.printf("[net] Wi-Fi OK  IP=%s  RSSI=%d dBm\n",
                WiFi.localIP().toString().c_str(), WiFi.RSSI());
}

// ---------------------------------------------------------------- tarea de red

static WiFiUDP udp;              // un solo socket: solo esta tarea lo usa
static OscWriter osc;
static uint8_t rxBuf[1500];

static IPAddress tdIp;           // a dónde mandamos los datos
static uint16_t tdDataPort = PORT_TD_DATA;
static bool manualTarget = false;
static uint32_t lastHeardMs = 0; // última vez que TD nos habló
static bool tdAlive = false;
static uint32_t txErrors = 0;    // envíos fallidos (normalmente por falta de búferes de Wi-Fi)

// Manda lo que haya en `osc` a TouchDesigner y cuenta los fallos.
// Devuelve true si el paquete salió.
static bool sendToTd() {
  bool ok = udp.beginPacket(tdIp, tdDataPort);
  if (ok) {
    udp.write(osc.data(), osc.size());
    ok = udp.endPacket();
  }
  if (!ok) txErrors++;
  return ok;
}

static void sendHello() {
  osc.reset();   // mensaje suelto: no debe quedar pegado al último bundle de sensores
  osc.beginMessage(OSC_PREFIX "/hello", ",ssis");
  osc.pushString(gSettings->name.c_str());
  osc.pushString(WiFi.localIP().toString().c_str());
  osc.pushInt(PORT_STICK);
  osc.pushString(FW_VERSION);
  osc.endMessage();

  // Broadcast de la subred (ej. 192.168.1.255): le llega a todos los PCs de la red.
  // Si la IP de TD está fijada a mano, se manda directo a esa IP.
  IPAddress dest = manualTarget ? tdIp : WiFi.broadcastIP();
  udp.beginPacket(dest, PORT_TD_CONTROL);
  udp.write(osc.data(), osc.size());
  udp.endPacket();
}

// Mensajes que llegan desde TouchDesigner.
static void onMessage(const OscMessage& m, void* ctx) {
  IPAddress from = *static_cast<IPAddress*>(ctx);

  if (m.is(OSC_PREFIX "/ctrl/hello")) {
    // TD respondió al broadcast: desde ahora le mandamos todo a su IP.
    if (!manualTarget) tdIp = from;
    if (m.argCount >= 1) tdDataPort = uint16_t(m.getInt(0, PORT_TD_DATA));
    if (!tdAlive) Serial.printf("[net] TouchDesigner encontrado en %s:%u\n",
                                from.toString().c_str(), tdDataPort);
  } else if (m.is(OSC_PREFIX "/ctrl/ping")) {
    // latido: no hace nada más que refrescar lastHeardMs (abajo)
  } else if (m.is(OSC_PREFIX "/ctrl/yaw/zero")) {
    gState.requestYawZero();   // lo aplica la tarea de sensores
  } else if (m.is(OSC_PREFIX "/ctrl/mic/calibrate")) {
    gState.requestMicCalibrate();   // lo aplica la tarea de audio
  } else {
    // Fase 2: aquí se despacharán los comandos (texto, color, tonos, IR...)
    return;
  }
  if (manualTarget || from == tdIp) {
    lastHeardMs = millis();
    tdAlive = true;
  }
}

static void receiveAll() {
  int n;
  while ((n = udp.parsePacket()) > 0) {
    IPAddress from = udp.remoteIP();
    int len = udp.read(rxBuf, sizeof(rxBuf));
    if (len > 0) oscParse(rxBuf, size_t(len), onMessage, &from);
  }
}

static void addButton(const char* base, const ButtonData& b) {
  char addr[40];
  osc.addInt(base, b.pressed);
  snprintf(addr, sizeof(addr), "%s/hold", base);   osc.addInt(addr, b.holding);
  snprintf(addr, sizeof(addr), "%s/press", base);  osc.addInt(addr, int32_t(b.presses));
  snprintf(addr, sizeof(addr), "%s/click", base);  osc.addInt(addr, int32_t(b.clicks));
  snprintf(addr, sizeof(addr), "%s/dclick", base); osc.addInt(addr, int32_t(b.dclicks));
  snprintf(addr, sizeof(addr), "%s/long", base);   osc.addInt(addr, int32_t(b.holds));
}

static bool sendSensors() {
  SensorData s = gState.sensors();
  static int32_t seq = 0;

  osc.beginBundle();
  // Contador de paquetes: en TD sirve para saber si llegan datos y si se pierden.
  osc.addInt(OSC_PREFIX "/seq", seq++);

  osc.addFloat(OSC_PREFIX "/imu/acc/x", s.ax);
  osc.addFloat(OSC_PREFIX "/imu/acc/y", s.ay);
  osc.addFloat(OSC_PREFIX "/imu/acc/z", s.az);
  osc.addFloat(OSC_PREFIX "/imu/gyro/x", s.gx);
  osc.addFloat(OSC_PREFIX "/imu/gyro/y", s.gy);
  osc.addFloat(OSC_PREFIX "/imu/gyro/z", s.gz);
  osc.addFloat(OSC_PREFIX "/imu/lin/x", s.lx);
  osc.addFloat(OSC_PREFIX "/imu/lin/y", s.ly);
  osc.addFloat(OSC_PREFIX "/imu/lin/z", s.lz);

  osc.addFloat(OSC_PREFIX "/orient/quat/w", s.qw);
  osc.addFloat(OSC_PREFIX "/orient/quat/x", s.qx);
  osc.addFloat(OSC_PREFIX "/orient/quat/y", s.qy);
  osc.addFloat(OSC_PREFIX "/orient/quat/z", s.qz);
  osc.addFloat(OSC_PREFIX "/orient/roll", s.roll);
  osc.addFloat(OSC_PREFIX "/orient/pitch", s.pitch);
  osc.addFloat(OSC_PREFIX "/orient/yaw", s.yaw);

  osc.addFloat(OSC_PREFIX "/motion/energy", s.energy);
  osc.addInt(OSC_PREFIX "/motion/still", s.still);
  osc.addInt(OSC_PREFIX "/motion/shaking", s.shaking);
  osc.addInt(OSC_PREFIX "/motion/tap", int32_t(s.taps));
  osc.addInt(OSC_PREFIX "/motion/shake", int32_t(s.shakes));

  addButton(OSC_PREFIX "/btn/a", s.btn[0]);
  addButton(OSC_PREFIX "/btn/b", s.btn[1]);

  if (!osc.ok()) {   // no cabe en un paquete: no debería pasar
    static bool warned = false;
    if (!warned) { Serial.println("[net] ERROR: el bundle no cabe en un paquete"); warned = true; }
    return false;
  }
  static bool sizeLogged = false;
  if (!sizeLogged) {
    Serial.printf("[net] bundle de sensores: %u bytes (max %u)\n", unsigned(osc.size()), unsigned(OscWriter::CAPACITY));
    sizeLogged = true;
  }
  return sendToTd();
}

// Segundo bundle (50 Hz): todo el micrófono. Va aparte porque junto con los
// sensores no cabría en un solo paquete Wi-Fi.
static void sendAudio() {
  static uint32_t lastFrames = 0;
  AudioData a = gState.audio();
  if (a.frames == lastFrames) return;   // el micrófono no ha procesado nada nuevo
  lastFrames = a.frames;

  osc.beginBundle();
  osc.addFloat(OSC_PREFIX "/mic/rms", a.rms);
  osc.addFloat(OSC_PREFIX "/mic/peak", a.peak);
  osc.addFloat(OSC_PREFIX "/mic/db", a.db);
  osc.addFloat(OSC_PREFIX "/mic/level", a.level);
  osc.addInt(OSC_PREFIX "/mic/beat", int32_t(a.beats));
  osc.addInt(OSC_PREFIX "/mic/calibrating", a.calibrating);
  char addr[24];
  for (int b = 0; b < AUDIO_BANDS; b++) {
    snprintf(addr, sizeof(addr), OSC_PREFIX "/mic/band/%d", b);
    osc.addFloat(addr, a.bands[b]);
  }
  if (!osc.ok()) return;
  sendToTd();
}

// Tercer bundle (2 Hz): batería, temperatura y salud de la conexión.
static void sendSystem(const NetStatus& st) {
  SystemData sys = gState.system();
  osc.beginBundle();
  if (sys.valid) {
    osc.addFloat(OSC_PREFIX "/sys/bat/level", sys.batPct / 100.0f);
    osc.addFloat(OSC_PREFIX "/sys/bat/volt", sys.batVolt);
    osc.addInt(OSC_PREFIX "/sys/bat/charging", sys.charging);
    osc.addInt(OSC_PREFIX "/sys/usb", sys.usb);
    osc.addFloat(OSC_PREFIX "/sys/temp", sys.tempC);
  }
  osc.addInt(OSC_PREFIX "/sys/rssi", st.rssi);
  osc.addFloat(OSC_PREFIX "/sys/hz", st.sendHz);
  osc.addInt(OSC_PREFIX "/sys/txerr", int32_t(st.txErrors));
  osc.addFloat(OSC_PREFIX "/sys/gap", st.maxGapMs);
  osc.addFloat(OSC_PREFIX "/sys/uptime", millis() / 1000.0f);
  if (!osc.ok()) return;
  sendToTd();
}

static void netTask(void*) {
  udp.begin(PORT_STICK);

  manualTarget = tdIp.fromString(gSettings->targetIp);
  if (manualTarget) Serial.printf("[net] IP de TD fijada a mano: %s\n", tdIp.toString().c_str());

  const TickType_t period = pdMS_TO_TICKS(1000 / SEND_HZ);
  TickType_t lastWake = xTaskGetTickCount();
  uint32_t lastHelloMs = 0, hzWindowMs = millis(), sentInWindow = 0;
  uint32_t lastSendUs = 0;
  float gapMaxMs = 0;
  NetStatus st;

  for (;;) {
    vTaskDelayUntil(&lastWake, period);   // ritmo fijo, aunque una vuelta tarde más

    receiveAll();
    // La hora se toma DESPUÉS de leer los mensajes: si se tomara antes,
    // lastHeardMs podría quedar "en el futuro" y la resta sin signo de abajo
    // daría un número gigante (TD parecería desconectado sin estarlo).
    uint32_t now = millis();

    if (tdAlive && now - lastHeardMs > TD_TIMEOUT_MS) {
      tdAlive = false;
      if (!manualTarget) tdIp = IPAddress();
      Serial.println("[net] TouchDesigner no responde, buscando...");
    }

    bool wifiOk = WiFi.isConnected();
    if (wifiOk && !tdAlive && now - lastHelloMs >= HELLO_INTERVAL_MS) {
      lastHelloMs = now;
      sendHello();
    }

    // Con IP manual se envía siempre; en automático, solo cuando TD respondió.
    if (wifiOk && (tdAlive || manualTarget) && uint32_t(tdIp) != 0) {
      // Hz y "gap" cuentan solo los envíos que SALIERON: si el Wi-Fi se
      // corta, el panel lo muestra (Hz baja, gap sube) en vez de seguir en 100.
      if (sendSensors()) {
        uint32_t us = micros();
        if (lastSendUs != 0) gapMaxMs = max(gapMaxMs, (us - lastSendUs) / 1000.0f);
        lastSendUs = us;
        sentInWindow++;
      }
      static uint32_t cycle = 0;
      ++cycle;
      if (cycle % AUDIO_SEND_DIV == 0) sendAudio();
      if (cycle % (SEND_HZ / SYSTEM_SEND_HZ) == 1) sendSystem(st);
    } else {
      lastSendUs = 0;
    }

    if (now - hzWindowMs >= 1000) {
      st.sendHz = sentInWindow * 1000.0f / float(now - hzWindowMs);
      sentInWindow = 0;
      hzWindowMs = now;
      st.rssi = int8_t(WiFi.RSSI());
      st.maxGapMs = gapMaxMs;
      gapMaxMs = 0;
    }
    st.txErrors = txErrors;
    st.wifi = wifiOk;
    st.ip = uint32_t(WiFi.localIP());
    st.td = tdAlive;
    st.tdIp = uint32_t(tdIp);
    st.manualTarget = manualTarget;
    gState.setNet(st);
  }
}

void netStartTask() {
  // Núcleo 1, prioridad alta: el envío no debe esperar a nada.
  xTaskCreatePinnedToCore(netTask, "net", 6144, nullptr, 6, nullptr, 1);
}
