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
| `/s3/seq` | int | packet counter, increments every bundle | 100 Hz | 1a |
| `/s3/imu/acc/x` `y` `z` | float | g (≈ −8…8; 1 g at rest on the Z axis) | 100 Hz | 1a |
| `/s3/imu/gyro/x` `y` `z` | float | degrees/s (≈ −2000…2000) | 100 Hz | 1a |
| `/s3/hello` | string, string, int, string | name, IP, stick port, firmware version | 1 Hz while searching | 1a |

In TouchDesigner the OSC In CHOP strips the `/s3` segment, so channels are named `seq`, `imu/acc/x`, …

> Planned (not implemented yet): orientation (euler + quaternion), button and motion events, microphone RMS/peak and FFT bands, battery / temperature / RSSI. This table is updated as each phase lands.

## TouchDesigner → stick

| Address | Args | Meaning | Since |
|---|---|---|---|
| `/s3/ctrl/hello` | int dataPort | Reply to `/s3/hello`: "send your data to me on this port" | 1a |
| `/s3/ctrl/ping` | int | Heartbeat, once per second | 1a |

Phase 2 (screen text/color, tones, brightness, IR) will add more `/s3/ctrl/...` commands here.
