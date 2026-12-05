# m5sticks3-touchdesigner-bridge

Stream every sensor of an **M5Stack StickS3** to **TouchDesigner** in real time over Wi-Fi (OSC/UDP), with zero IP typing.

- **Motion:** accelerometer, gyroscope, linear acceleration, orientation (quaternion + pitch/roll/yaw), tap, shake, still/shaking, motion energy.
- **Buttons:** pressed, hold, press, click, double click and long press for both keys.
- **Microphone:** level, RMS, peak, dB, 16 frequency bands and beat detection, calibrated to the room noise.
- **System:** battery, charging, USB, chip temperature, Wi-Fi signal and link health.

Sensor data goes out at **100 Hz**, audio at 50 Hz and system info at 2 Hz. The stick finds TouchDesigner by itself on the local network.

> [Leer en español](#español)

## What's in the repo

| Path | What it is |
|---|---|
| `firmware/` | PlatformIO firmware for the StickS3 (Arduino + M5Unified) |
| `touchdesigner/S3Bridge.tox` | Drop-in TouchDesigner component: receives everything, with a status panel and a built-in demo |
| `touchdesigner/bridge.toe` | Example project with S3Bridge already in it (used to develop the .tox) |
| `touchdesigner/scripts/` | Source of the S3Bridge scripts (synced into `bridge.toe`) |
| `docs/osc-schema.md` | Every OSC address, unit and range |
| `tools/stick_screenshot.py` | Saves a screenshot of the stick's screen over USB (for making visuals) |

## You need

- An M5Stack StickS3
- A 2.4 GHz Wi-Fi network (the ESP32-S3 has no 5 GHz). The PC running TouchDesigner must be on the **same network**.
- [PlatformIO](https://platformio.org/) (the VS Code extension or the CLI) to flash the firmware
- TouchDesigner (developed and tested on build 2025.33500)

## 1. Flash the firmware

```
cd firmware
pio run -t upload
```

Plug the stick in with USB-C first. Uploads are automatic (no button dance). To see the stick's log: `pio device monitor`.

If an upload fails halfway, erase the flash completely and try again: `pio run -t erase`, then `pio run -t upload`.

## 2. Connect the stick to Wi-Fi

The first time (or after a factory reset) the stick has no Wi-Fi saved, so it creates its own network:

1. On your phone or PC, join the Wi-Fi network **`S3-Setup`**.
2. A setup page opens (if not, browse to `192.168.4.1`).
3. Pick your network and type its password. Leave **TouchDesigner IP** empty for automatic discovery.
4. Save. The stick reboots and connects. From now on it remembers the network.

**Factory reset:** hold **KEY1 + KEY2 while powering on**. It erases the saved Wi-Fi and settings.

## 3. Use it in TouchDesigner

1. Drag `touchdesigner/S3Bridge.tox` into your project.
2. Turn the stick on. In a second or two the panel turns green: **Connected**, with the stick's name and IP.

That's it. The stick broadcasts `/s3/hello` on the network; S3Bridge replies, and from then on the stick sends its data straight to your PC.

**Firewall:** the first time, Windows may ask whether TouchDesigner can use the network. Allow it on **private networks**, otherwise nothing arrives. S3Bridge listens on UDP **9000** (data) and **9002** (control); the stick listens on 9001.

### Outputs

S3Bridge has one output per data group. **TouchDesigner orders component outputs alphabetically by name**, so from top to bottom they are:

| # | Output | Channels |
|---|---|---|
| 0 | `out_buttons` | `btn/a`, `btn/b` (pressed), `…/hold` (held past 0.6 s), `…/press`, `…/click`, `…/dclick`, `…/long` |
| 1 | `out_demo` | TOP: the demo image, 1280×720 |
| 2 | `out_imu` | `imu/acc/*` (g), `imu/gyro/*` (°/s), `imu/lin/*` (g, gravity removed) |
| 3 | `out_mic` | `mic/level`, `mic/rms`, `mic/peak`, `mic/db`, `mic/band/0…15`, `mic/beat`, `mic/calibrating` |
| 4 | `out_motion` | `motion/energy`, `motion/still`, `motion/shaking`, `motion/tap`, `motion/shake` |
| 5 | `out_orient` | `orient/quat/*`, `orient/pitch`, `orient/roll`, `orient/yaw` (−180…180), `orient/yaw360` (0…360) |
| 6 | `out_raw` | everything, exactly as received |
| 7 | `out_sys` | `sys/bat/level` (0…1), `sys/bat/volt`, `sys/bat/charging`, `sys/usb`, `sys/temp`, `sys/rssi`, `sys/hz`, `sys/txerr`, `sys/gap`, `sys/uptime`, `sys/locked` |

Hover over a connector in TouchDesigner to see its name.

**Events are pulses.** On the stick, events (click, tap, beat…) are counters that only go up, so none is lost if a packet drops. In the grouped outputs S3Bridge turns them into **1-frame pulses** (1 on the frame the event happens, 0 otherwise), ready to trigger things. `out_raw` keeps the raw counters.

**Keep the timeline playing.** Pulses, smoothing and anything time-based in TouchDesigner stop while the timeline is paused (the play button at the bottom of the window). `out_raw` still updates, but the grouped outputs freeze.

### Parameters (Bridge page)

| Parameter | What it does |
|---|---|
| Data Port / Control Port | UDP ports TouchDesigner listens on (9000 / 9002) |
| Connected, Stick IP, Stick Name, Stick Firmware | Read-only connection info |
| Yaw = 0 | Makes the current heading the new front (yaw 0°) |
| Recalibrate mic | Re-measures the room noise. Stay quiet for 2 s |
| Test demo | Turns the built-in demo on or off. **On by default**; turn it off to save GPU/CPU (when off it costs nothing) |
| Show demo in a window | Turns the demo on and opens it in a window |

The panel's buttons do the same as these parameters.

### The demo

![The S3Bridge demo: 3D model of the stick, microphone bands, button and motion events](docs/img/demo.png)

The built-in demo shows a 3D model of the stick that follows your hand, the microphone bars (the background flashes on each beat), live indicators for every button and motion event, and the recalibration lock state. Use it to check that everything works, then turn **Test demo** off.

### A complete example project

[m5sticks3-eye](https://github.com/SebastianGranadosJ/m5sticks3-eye) is a separate project built on this bridge: a 3D eye in TouchDesigner whose gaze follows the stick, plus a matching eye on the stick's own screen while it is locked. Use it as a template for your own projects.

## Buttons on the stick

| Gesture | Action |
|---|---|
| Hold **KEY1** (front) 0.6 s | Yaw = 0 (new front) **and** recalibrate the mic |
| Hold **KEY2** (side) 0.6 s | Recalibrate the mic only |
| Hold **KEY1 + KEY2** 1 s | Lock / unlock recalibration |
| Hold **KEY1 + KEY2** at power-on | Factory reset (erase Wi-Fi and settings) |

**Recalibration lock.** Once your setup is right, lock it so nobody re-centers the yaw or recalibrates the mic by accident. While locked, neither the keys nor TouchDesigner can recalibrate and `sys/locked` is 1. Single-key holds still reach TouchDesigner as normal button events. Rebooting the stick unlocks it.

**Lock visual.** Locking also turns the stick's screen into a show piece: after the "Recalibration LOCKED" message, the status page gives way to a **lock visual**. The firmware ships a minimal example (a circle that follows the tilt and pulses with the music); unlock and the status page comes back. Visuals are modular: write your own in a single C++ class, in this repo or in your own project. See [firmware/src/visuals/README.md](firmware/src/visuals/README.md).

## Good to know

- **Yaw drifts slowly.** The stick has no magnetometer, so nothing anchors "north". Pitch and roll stay correct thanks to gravity; yaw slowly wanders (very little at rest, more while moving). Hold KEY1 or pulse **Yaw = 0** to re-center it. Position in space is not available (that cannot be computed reliably from an IMU alone).
- **Mic calibration.** At power-on the stick measures the room noise for 2 s and uses it as zero. Keep quiet meanwhile, or recalibrate later.
- **Battery percentage** is estimated from the voltage with a Li-ion curve, so treat it as a guide. **Temperature** is the chip's, which runs 20–30 °C above the room.
- **Fixed IP:** if broadcast is blocked on your network (some university or office networks), type the PC's IP in the **TouchDesigner IP** field of the portal.

## Roadmap

- **Phase 1** (done): every sensor from the stick to TouchDesigner.
- **Phase 2**: TouchDesigner controls the stick (screen text and color, tones, brightness, IR).

## Developing the .tox

Edit S3Bridge in `touchdesigner/bridge.toe`; its scripts are synced to `touchdesigner/scripts/`. To export a new `S3Bridge.tox`, right-click the `export_tox` DAT in `bridge.toe` and choose **Run Script**. It embeds the scripts in the .tox so it works in any project.

## License

[MIT](LICENSE)

---

## Español

Este proyecto manda en tiempo real todos los sensores del **M5Stack StickS3** a **TouchDesigner** por Wi-Fi (OSC/UDP), sin escribir ninguna IP. Envía movimiento, orientación, botones, micrófono y estado del sistema: los sensores a 100 Hz, el audio a 50 Hz y el sistema a 2 Hz.

### Cómo empezar

1. **Flashear el firmware:** conecta el stick por USB-C y en la carpeta `firmware` corre `pio run -t upload`. Si falla a medias, borra todo con `pio run -t erase` y vuelve a subirlo.
2. **Conectarlo al Wi-Fi:** la primera vez el stick crea la red **`S3-Setup`**. Conéctate desde el celular o el PC, se abre una página (si no, entra a `192.168.4.1`), elige tu red y escribe la contraseña. Deja vacío el campo de la IP de TouchDesigner. La red tiene que ser de 2.4 GHz y la misma del PC.
3. **En TouchDesigner:** arrastra `touchdesigner/S3Bridge.tox` a tu proyecto y prende el stick. En un par de segundos el panel se pone verde con "Connected". Si Windows pregunta por el firewall, permite TouchDesigner en redes privadas.

### Qué sale del componente

Cada grupo de datos tiene su salida. TouchDesigner ordena las salidas **alfabéticamente**: `out_buttons`, `out_demo` (la imagen de la demo), `out_imu`, `out_mic`, `out_motion`, `out_orient`, `out_raw` y `out_sys`. Los eventos (clic, tap, beat…) salen como **pulsos de un cuadro**, listos para disparar cosas; `out_raw` trae los contadores tal como llegan. El detalle de cada canal está en [docs/osc-schema.md](docs/osc-schema.md).

### Botones del stick

- **Mantener KEY1** (frontal) 0.6 s: el frente actual pasa a ser yaw 0 y se recalibra el micrófono.
- **Mantener KEY2** (lateral) 0.6 s: solo recalibra el micrófono.
- **Mantener KEY1 + KEY2** 1 s: bloquea o desbloquea la recalibración. Bloqueado, ni los botones ni TouchDesigner pueden recalibrar. Al reiniciar se desbloquea.

**Visual del bloqueo.** Al bloquear, la pantalla del stick deja de mostrar el estado y pasa a una **visual**. El firmware trae un ejemplo mínimo (un círculo que sigue la inclinación y late con la música). Pensado para shows. Puedes crear tus propias visuales con una clase de C++, aquí o en tu propio proyecto: la guía está en [firmware/src/visuals/README.md](firmware/src/visuals/README.md).
- **KEY1 + KEY2 al encender:** borra el Wi-Fi y la configuración.

### La demo

![La demo de S3Bridge: modelo 3D del stick, bandas del micrófono, eventos de botones y movimiento](docs/img/demo.png)

S3Bridge trae una demo encendida por defecto: un modelo 3D del stick que sigue tu mano, las barras del micrófono, los eventos de botones y movimiento, y el estado del bloqueo. Sirve para comprobar que todo funciona. Si quieres ahorrar recursos, apaga **Test demo** en los parámetros.

[m5sticks3-eye](https://github.com/SebastianGranadosJ/m5sticks3-eye) es un proyecto aparte hecho sobre este bridge: un ojo 3D en TouchDesigner que mira hacia donde apuntas el stick, más un ojo en la pantalla del stick mientras está bloqueado. Sirve de plantilla para tus propios proyectos.

### A tener en cuenta

- El **yaw se desvía** con el tiempo porque el stick no tiene brújula. Mantén KEY1 o usa **Yaw = 0** para volver a centrarlo. La posición en el espacio no se puede calcular.
- Al encender, el stick mide el ruido del lugar durante 2 s: quédate en silencio o recalibra después.
- El porcentaje de batería es una estimación y la temperatura es la del chip, no la del ambiente.
- Deja el timeline de TouchDesigner en play: si está en pausa, los pulsos y el suavizado se congelan.
- Si tu red bloquea el broadcast (pasa en algunas redes de universidad), escribe la IP del PC en el portal.
