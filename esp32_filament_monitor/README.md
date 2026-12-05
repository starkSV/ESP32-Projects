# esp32-filament-monitor

An ESP32 and an AHT10 sensor sealed inside a filament storage box, sending humidity readings and alerts to [ntfy](https://ntfy.sh).

I built it for the spools that don't fit in my Bambu Lab AMS 2 Pro. They sit in an airtight container with silica gel, and the box can't tell me when something goes wrong, so this does.

## What it does

The ESP32 reads humidity and temperature once a minute and posts to two ntfy topics:

| Topic | What goes there |
| --- | --- |
| Alert topic (`filament-box`) | Only the two alerts below, with sound |
| Log topic (`filament-box-log`) | A boot message and a silent reading every 10 minutes, so the ntfy app works as a log |

Two alerts:

- **Lid might be open:** humidity rises by `FAST_RISE_DELTA` (5 points) or more within `WINDOW_MIN` (10 minutes).
- **Silica gel looks spent:** humidity stays at or above `SLOW_THRESHOLD` for `SLOW_CONFIRM` (15) readings in a row.

A lid alert suppresses the silica gel alert for an hour, so opening the box doesn't trigger both. Each alert has a one-hour cooldown.

In my box the sealed humidity settled around 8% with fresh silica gel, against roughly 65% room air. Opening the lid set off the lid alert within about a minute.

## Hardware

- ESP32 dev board (tested: ESP32 Dev Module, CP2102)
- AHT10 temperature and humidity sensor
- Jumper wires, optionally a breadboard
- A USB power bank

Wiring (AHT10 to ESP32):

| AHT10 | ESP32 |
| --- | --- |
| VIN | 3V3 |
| GND | GND |
| SDA | GPIO21 |
| SCL | GPIO22 |

The ESP32 stays awake on Wi-Fi, which keeps most power banks from switching themselves off. Deep sleep would last much longer, but many power banks cut out at that low a current.

## Setup

1. Install the **Adafruit AHTX0** library in the Arduino IDE (it pulls in BusIO and Unified Sensor). Board: **ESP32 Dev Module**.
2. Copy `filament_monitor/secrets.example.h` to `filament_monitor/secrets.h` and fill in your Wi-Fi details, both ntfy topic URLs and a publisher token.
3. If your ntfy server denies access by default, give the token write access to both topics.
4. Flash, seal the box, and let it settle for 30 to 60 minutes.
5. Set `SLOW_THRESHOLD` a few points above the level your box settles at, then reflash. The default of 40% is conservative; with a box that settles under 10%, around 20% catches spent silica gel much sooner.

## Notes

- `client.setInsecure()` skips TLS certificate checks when posting to ntfy. That is acceptable for a write-only token; swap in `setCACert()` with your server's root certificate if you want strict TLS.
- The silica gel alert is designed for a slow drift over days. I've only tested the lid alert so far.
- The sketch was written with help from an AI assistant and tested on my own hardware.

## License

[MIT](../LICENSE)
