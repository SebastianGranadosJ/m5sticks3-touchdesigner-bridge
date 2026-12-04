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
  wm.setDebugOutput(true);   // portal messages over USB (pio device monitor)
  wm.setTitle("S3 Bridge");

  // Extra portal field: fixed TouchDesigner IP (optional)
  static WiFiManagerParameter targetParam(
      "target", "TouchDesigner IP (empty = automatic)", settings.targetIp.c_str(), 40);
  gTargetParam = &targetParam;
  wm.addParameter(&targetParam);

  wm.setSaveParamsCallback([]() {
    gSettings->targetIp = String(gTargetParam->getValue());
    gSettings->targetIp.trim();
    settingsSave(*gSettings);
  });
  wm.setAPCallback([](WiFiManager*) { displayShowPortal(PORTAL_AP_NAME); });

  displayShowMessage("Connecting Wi-Fi...", WiFi.SSID().c_str());

  // autoConnect: uses the saved network; if that fails, opens the portal and waits.
  if (!wm.autoConnect(PORTAL_AP_NAME)) {
    displayShowMessage("Wi-Fi failed", "restarting...");
    delay(2000);
    ESP.restart();
  }

  // Very important for latency: by default Wi-Fi "sleeps" between packets to
  // save battery, which adds delays of 100 ms or more.
  WiFi.setSleep(false);
  Serial.printf("[net] Wi-Fi OK  IP=%s  RSSI=%d dBm\n",
                WiFi.localIP().toString().c_str(), WiFi.RSSI());
}

// ---------------------------------------------------------------- network task

static WiFiUDP udp;              // a single socket: only this task uses it
static OscWriter osc;
static uint8_t rxBuf[1500];

static IPAddress tdIp;           // where data is sent
static uint16_t tdDataPort = PORT_TD_DATA;
static bool manualTarget = false;
static uint32_t lastHeardMs = 0; // last time TD talked to us
static bool tdAlive = false;
static uint32_t txErrors = 0;    // failed sends (usually out of Wi-Fi buffers)

// Sends whatever is in `osc` to TouchDesigner and counts failures.
// Returns true if the packet went out.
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
  osc.reset();   // standalone message: must not stick to the last sensor bundle
  osc.beginMessage(OSC_PREFIX "/hello", ",ssis");
  osc.pushString(gSettings->name.c_str());
  osc.pushString(WiFi.localIP().toString().c_str());
  osc.pushInt(PORT_STICK);
  osc.pushString(FW_VERSION);
  osc.endMessage();

  // Subnet broadcast (e.g. 192.168.1.255): reaches every PC on the network.
  // If the TD IP was set manually, send straight to that IP.
  IPAddress dest = manualTarget ? tdIp : WiFi.broadcastIP();
  udp.beginPacket(dest, PORT_TD_CONTROL);
  udp.write(osc.data(), osc.size());
  udp.endPacket();
}

// Messages coming from TouchDesigner.
static void onMessage(const OscMessage& m, void* ctx) {
  IPAddress from = *static_cast<IPAddress*>(ctx);

  if (m.is(OSC_PREFIX "/ctrl/hello")) {
    // TD answered the broadcast: from now on everything goes to its IP.
    if (!manualTarget) tdIp = from;
    if (m.argCount >= 1) tdDataPort = uint16_t(m.getInt(0, PORT_TD_DATA));
    if (!tdAlive) Serial.printf("[net] TouchDesigner found at %s:%u\n",
                                from.toString().c_str(), tdDataPort);
  } else if (m.is(OSC_PREFIX "/ctrl/ping")) {
    // heartbeat: only refreshes lastHeardMs (below)
  } else if (m.is(OSC_PREFIX "/ctrl/yaw/zero")) {
    if (gState.locked()) Serial.println("[net] yaw/zero ignored: recalibration is locked");
    else gState.requestYawZero();   // applied by the sensors task
  } else if (m.is(OSC_PREFIX "/ctrl/mic/calibrate")) {
    if (gState.locked()) Serial.println("[net] mic/calibrate ignored: recalibration is locked");
    else gState.requestMicCalibrate();   // applied by the audio task
  } else {
    // Phase 2: commands (text, color, tones, IR...) will be dispatched here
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
  // Packet counter: lets TD tell whether data arrives and whether packets are lost.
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

  if (!osc.ok()) {   // does not fit in one packet: should never happen
    static bool warned = false;
    if (!warned) { Serial.println("[net] ERROR: bundle does not fit in one packet"); warned = true; }
    return false;
  }
  static bool sizeLogged = false;
  if (!sizeLogged) {
    Serial.printf("[net] sensor bundle: %u bytes (max %u)\n", unsigned(osc.size()), unsigned(OscWriter::CAPACITY));
    sizeLogged = true;
  }
  return sendToTd();
}

// Second bundle (50 Hz): all microphone data. Sent separately because together
// with the sensors it would not fit in a single Wi-Fi packet.
static void sendAudio() {
  static uint32_t lastFrames = 0;
  AudioData a = gState.audio();
  if (a.frames == lastFrames) return;   // the microphone has not processed anything new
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

// Third bundle (2 Hz): battery, temperature, recalibration lock and link health.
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
  osc.addInt(OSC_PREFIX "/sys/locked", gState.locked());   // recalibration lock (KEY1 + KEY2)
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
  if (manualTarget) Serial.printf("[net] TD IP set manually: %s\n", tdIp.toString().c_str());

  const TickType_t period = pdMS_TO_TICKS(1000 / SEND_HZ);
  TickType_t lastWake = xTaskGetTickCount();
  uint32_t lastHelloMs = 0, hzWindowMs = millis(), sentInWindow = 0;
  uint32_t lastSendUs = 0;
  float gapMaxMs = 0;
  NetStatus st;

  for (;;) {
    vTaskDelayUntil(&lastWake, period);   // fixed rate, even if one iteration takes longer

    receiveAll();
    // Time is taken AFTER reading messages: if taken before, lastHeardMs could
    // end up "in the future" and the unsigned subtraction below would give a
    // huge number (TD would look disconnected when it is not).
    uint32_t now = millis();

    if (tdAlive && now - lastHeardMs > TD_TIMEOUT_MS) {
      tdAlive = false;
      if (!manualTarget) tdIp = IPAddress();
      Serial.println("[net] TouchDesigner not responding, searching...");
    }

    bool wifiOk = WiFi.isConnected();
    if (wifiOk && !tdAlive && now - lastHelloMs >= HELLO_INTERVAL_MS) {
      lastHelloMs = now;
      sendHello();
    }

    // With a manual IP, always send; in automatic mode, only once TD has answered.
    if (wifiOk && (tdAlive || manualTarget) && uint32_t(tdIp) != 0) {
      // Hz and "gap" count only sends that actually WENT OUT: if Wi-Fi drops,
      // the panel shows it (Hz falls, gap rises) instead of staying at 100.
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
  // Core 1, high priority: sending must not wait on anything.
  xTaskCreatePinnedToCore(netTask, "net", 6144, nullptr, 6, nullptr, 1);
}
