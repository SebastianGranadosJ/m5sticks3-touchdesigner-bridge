# OSC schema

All messages use the prefix `/s3`. Everything is plain OSC 1.0 over UDP.

## Ports

| Port | Who listens | What |
|---|---|---|
| **9000** | PC – OSC In CHOP (`S3Bridge/oscin_data`) | Sensor data, one OSC bundle per send cycle |
| **9002** | PC – OSC In DAT (`S3Bridge/oscin_control`) | `/s3/hello` discovery messages |
| **9001** | Stick | Replies and commands from TouchDesigner |

Two ports on the PC because an OSC In CHOP and an OSC In DAT cannot share a port.

## Discovery (no IP typing needed)

```
stick ──/s3/hello  name ip port fw──►  PC:9002   (subnet broadcast, every 1 s, while not connected)
stick ◄──/s3/ctrl/hello  dataPort────  TD        (reply to the sender's IP)
stick ──sensor bundles (unicast)────►  PC:9000   (from now on, at 100 Hz)
stick ◄──/s3/ctrl/ping  1────────────  TD        (every 1 s; 3 s of silence = stick goes back to broadcasting)
```

If a fixed TouchDesigner IP is entered in the Wi-Fi portal, the stick skips the broadcast and talks to that IP directly.

## Stick → TouchDesigner

| Address | Type | Unit / range | Rate | Since |
|---|---|---|---|---|
All sensor messages travel together in **one bundle per cycle (100 Hz, ~1 KB)**.

### Core

| Address | Type | Unit / range | Since |
|---|---|---|---|
| `/s3/seq` | int | packet counter, +1 every bundle (detect drops / liveness) | 1a |
| `/s3/hello` | string, string, int, string | name, IP, stick port, firmware version — 1 Hz, only while searching | 1a |

### Axes

Hold the stick screen up, with the screen end ("nose") pointing away from you:

```
              nose (screen end)
                 ▲  +Y
                 │
     ◄───────────┼───────────►  +X  (right)
                 │
              (buttons)       +Z = out of the screen (up)
```

### IMU (BMI270, accel and gyro sampled at 200 Hz)

| Address | Type | Unit / range | Since |
|---|---|---|---|
| `/s3/imu/acc/x` `y` `z` | float | g, ±8 (≈ 1 g on Z when lying flat, screen up) | 1a |
| `/s3/imu/gyro/x` `y` `z` | float | °/s, ±2000, gyro bias removed automatically while still | 1a |
| `/s3/imu/lin/x` `y` `z` | float | g — linear acceleration (gravity removed using the orientation) | 1b |

### Orientation (Madgwick 6-axis fusion)

| Address | Type | Unit / range | Since |
|---|---|---|---|
| `/s3/orient/quat/w` `x` `y` `z` | float | unit quaternion, −1…1 (yaw re-centred) | 1b |
| `/s3/orient/pitch` | float | degrees, −90…90 — nose up is positive (rotation around X) | 1b |
| `/s3/orient/roll` | float | degrees, −180…180 — right side down is positive (rotation around Y, the long axis) | 1b |
| `/s3/orient/yaw` | float | degrees, −180…180 — turning right is positive (rotation around Z) | 1b |

Euler order is yaw → pitch → roll, like an aircraft. With the nose pointing straight up or down (pitch ≈ ±90°) roll and yaw become unstable (gimbal lock); use the quaternion if you need that range.

There is no magnetometer, so **yaw drifts slowly** (≈0.03°/min at rest thanks to automatic gyro-bias learning, more while moving). Hold **KEY1** (0.6 s) or send `/s3/ctrl/yaw/zero` to make the current heading the new 0°.

### Motion events

| Address | Type | Meaning | Since |
|---|---|---|---|
| `/s3/motion/energy` | float | smoothed motion intensity, 0 = still, ~1+ = vigorous | 1b |
| `/s3/motion/still` | int 0/1 | 1 after 0.5 s without moving | 1b |
| `/s3/motion/shaking` | int 0/1 | 1 while being shaken (stays on until motion calms for 0.3 s) | 1b |
| `/s3/motion/tap` | int counter | +1 on each short, sharp knock (ignored for 0.2 s around button presses) | 1b |
| `/s3/motion/shake` | int counter | +1 per shake gesture (max once per second) | 1b |

### Buttons (`a` = KEY1, front; `b` = KEY2, side)

| Address | Type | Meaning | Since |
|---|---|---|---|
| `/s3/btn/a` | int 0/1 | pressed right now | 1b |
| `/s3/btn/a/hold` | int 0/1 | held longer than 0.6 s | 1b |
| `/s3/btn/a/press` | int counter | +1 on every press (immediate) | 1b |
| `/s3/btn/a/click` | int counter | +1 on a single click (decided 0.3 s after release, once no second click came) | 1b |
| `/s3/btn/a/dclick` | int counter | +1 on a double click (two clicks less than 0.3 s apart) | 1b |
| `/s3/btn/a/long` | int counter | +1 when a press reaches 0.6 s | 1b |
| `/s3/btn/b…` | | same set for KEY2 | 1b |

**Why counters?** A one-frame pulse can be lost (UDP drops a packet, or TD samples between bundles). A counter never loses an event: trigger on *change*. The `S3Bridge` component will convert them to pulses for you.

In TouchDesigner the OSC In CHOP strips the `/s3` segment, so channels are named `seq`, `imu/acc/x`, `orient/yaw`, `btn/a/click`, …

> Planned (not implemented yet): microphone RMS/peak and FFT bands, battery / temperature / RSSI.

## TouchDesigner → stick

| Address | Args | Meaning | Since |
|---|---|---|---|
| `/s3/ctrl/hello` | int dataPort | Reply to `/s3/hello`: "send your data to me on this port" | 1a |
| `/s3/ctrl/ping` | int | Heartbeat, twice per second | 1a |
| `/s3/ctrl/yaw/zero` | (none) | Make the current heading yaw = 0° | 1b |

Phase 2 (screen text/color, tones, brightness, IR) will add more `/s3/ctrl/...` commands here.
