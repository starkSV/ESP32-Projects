# esp32-dumb-home

Four small ESP32 builds that make ordinary appliances react on their own. Each one uses an ESP32 dev board and one cheap sensor, and reuses things I already had at home: Tapo smart plugs and a Tapo bulb, Home Assistant, a self-hosted ntfy server, and a PC.

> **Status:** each build was tested on my own setup, one at a time, on a breadboard. Treat them as working experiments, not products.

| Folder | What it does | Sensor | Talks to |
|---|---|---|---|
| [`thermostat`](./thermostat) | Switches a dumb AC (or a space heater in winter) through a smart plug, based on room temperature | AHT10 | Home Assistant webhooks |
| [`bulb`](./bulb) | Turns a smart bulb off when brighter light arrives, and back on when it goes | BH1750 | Home Assistant webhooks |
| [`fridge`](./fridge) | Pushes a phone alert when the fridge stays too warm, for example during a long power cut | DS18B20 probe | ntfy |
| [`monitor`](./monitor) | Sets desktop monitor brightness from the room light over DDC/CI | BH1750 | A Python script on the PC (USB serial) |

Each sketch lives in its own folder, because the Arduino IDE compiles every `.ino` in a folder together.

## Hardware

- ESP32 dev board (30-pin NodeMCU style, CP2102), one per build. The builds don't need to run at the same time.
- AHT10 temperature and humidity module (thermostat)
- BH1750 / GY-30 light sensor (bulb, monitor). Tie `ADO` to GND for address `0x23`. The chip face has to point at the light it measures.
- Waterproof DS18B20 probe and a 4.7k resistor (fridge)
- Optional: a 1.3" SH1106 I2C OLED for the thermostat (`USE_OLED 1`). It's only a reference display.

## Wiring

**I2C sensors (AHT10, BH1750, OLED)**

| Module pin | ESP32 pin |
|---|---|
| VCC / VIN | 3V3 |
| GND | GND |
| SDA | GPIO21 |
| SCL | GPIO22 |

**DS18B20 probe**

| Probe wire | ESP32 pin |
|---|---|
| Red | 3V3 |
| Black | GND |
| Yellow (data) | GPIO4 |
| 4.7k resistor | between data (GPIO4) and 3V3 |

Check the wire colours on your probe before powering it.

## Libraries (Arduino IDE / Library Manager)

- `Adafruit AHTX0` (thermostat; it pulls in Adafruit Unified Sensor and BusIO)
- `BH1750` by Christopher Laws (bulb, monitor)
- `OneWire` by Paul Stoffregen and `DallasTemperature` by Miles Burton (fridge)
- `U8g2` by olikraus (thermostat, only if `USE_OLED` is `1`)

Board: `ESP32 Dev Module`. Serial Monitor and Plotter at 115200 baud. Each sketch prints `label:value` lines, so the Serial Plotter draws them.

## Home Assistant webhooks (thermostat and bulb)

The ESP32 sends a plain POST to a webhook, and an automation does the switching. Create one automation per webhook (Settings > Automations > Create > Edit in YAML), use long random webhook IDs, and put the matching URLs in `secrets.h`.

Thermostat (replace `switch.your_plug` with your plug's entity):

```yaml
alias: ESP32 thermostat - plug on
triggers:
  - trigger: webhook
    webhook_id: LONG_RANDOM_ID_ON
    allowed_methods: [POST]
    local_only: true
actions:
  - action: switch.turn_on
    target:
      entity_id: switch.your_plug
```

Make the "plug off" automation the same way with `switch.turn_off` and its own ID.

Bulb (replace `light.your_bulb`). The time condition stops the bulb coming on at night, for example after a power cut reboots the ESP32:

```yaml
alias: ESP32 bulb on
triggers:
  - trigger: webhook
    webhook_id: LONG_RANDOM_ID_ON
    allowed_methods: [POST]
    local_only: true
conditions:
  - condition: time
    after: "06:00:00"
    before: "23:00:00"
actions:
  - action: light.turn_on
    target:
      entity_id: light.your_bulb
    data:
      brightness_pct: 50
```

```yaml
alias: ESP32 bulb off
triggers:
  - trigger: webhook
    webhook_id: LONG_RANDOM_ID_OFF
    allowed_methods: [POST]
    local_only: true
actions:
  - action: light.turn_off
    target:
      entity_id: light.your_bulb
```

Disable any existing automations that switch the same plug or bulb, or they will fight the ESP32.

## The builds

### thermostat

Reads the AHT10 every 10 seconds, averages the last six readings, and switches the plug with hysteresis: on at `ON_TEMP`, off at `OFF_TEMP`. `COOL_MODE` flips the direction, `true` for an AC in summer and `false` for a heater in winter, so one plug and one sketch cover both seasons.

Safety rails:

- `MIN_OFF_MS` (5 min): minimum off time, which protects the AC compressor. It also applies after a reboot.
- `MAX_ON_MS` (4 h) and `LOCKOUT_MS` (30 min): if the plug has been on too long (a wrong mode, a stuck sensor), it is forced off and stays off for the lockout.
- Safe boot: the sketch sends "off" at boot so the plug and the ESP32 agree.
- `DRY_RUN`: prints decisions without sending anything.

Notes:

- Cutting power only works as an on/off if your AC **resumes its previous state** when power returns. Test that first with your remote. Set the AC's own setpoint below `OFF_TEMP` so the AC never stops itself before the ESP32 does.
- Check the plug's rating against the appliance. I used a 16A Tapo P110.
- Set the plug's own auto-off timer as a backstop in case the ESP32 freezes with the appliance on.
- `ON_TEMP` 25 / `OFF_TEMP` 24 are the values from my test run. Pick your own.

### bulb

At every boot it calibrates: bulb off, read the room; bulb on at 50%, read how much light the bulb adds. Then it sets its own thresholds: on below the dark level plus half the bulb's light, off above the dark level plus 1.75x the bulb's light. That way the bulb's own light can never switch it off; only extra light (daylight, another lamp) can.

In my room: dark 0.0 lux, bulb at 50% 43.3 lux, so on below 21.7 and off above 75.8.

Notes:

- Calibrate with other lights off and the room dark. If the ESP32 reboots in daylight, it calibrates against the daylight. `CALIBRATE false` uses the fixed fallback thresholds instead.
- I tested it with a second, brighter ordinary bulb standing in for daylight, because my room gets no direct sunlight. In a room with real sunlight you may need to retune.
- If you switch the bulb off by hand, the sketch won't switch it back on until the light level changes past a threshold.

### fridge

The probe sits inside the fridge (the cable goes through the door seal on the hinge side) and the ESP32 stays outside. Every 30 seconds it reads the probe and averages the last four readings.

- At or above `WARM_C` (8 °C) for `WARM_FOR_MS` (10 min): high-priority "Fridge too warm" push, repeated every `REPEAT_MS` (30 min) while it stays warm.
- At or below `RECOVER_C` (6 °C): "Fridge back to normal".
- Five failed reads in a row: "Fridge probe problem".
- `DEMO true` shortens the timings (5 s reads, 1 min warm, 2 min repeat) for testing on a desk.

Notes:

- During a power cut, the ESP32, your router and your ntfy server need to stay powered (inverter or UPS), or nothing gets sent.
- A self-hosted ntfy with `auth-default-access: deny-all` returns **403** to anonymous posts. Create a user that can only write to the topic (`ntfy user add`, then `ntfy access USER TOPIC write-only`) and put it in `secrets.h`.
- For https URLs the sketch skips certificate checks (`setInsecure()`). That's acceptable on a home network; pin the certificate if you need more.
- Putting the probe in a small container of water makes it react like food instead of air, so opening the door doesn't trigger alerts.

### monitor

The ESP32 is just a USB light sensor: it prints `LUX:43.3` once a second. No Wi-Fi, no secrets. `auto_brightness.py` on the PC reads it, smooths it, maps it to a brightness percentage, and sets every monitor that answers DDC/CI.

```
pip install pyserial monitorcontrol
python ddc_test.py          # which monitors answer, and which is which
python auto_brightness.py   # close the Arduino Serial Monitor/Plotter first
```

- Set `PORT` (default `COM5`) to your ESP32's port. `DARK_LUX` and `BRIGHT_LUX` set the lux range that maps to `MIN_PCT`..`MAX_PCT`. Tune `BRIGHT_LUX` to the brightest your room gets.
- It writes at most every 5 seconds and only when the target moves by 4% or more, so the screens don't pulse.
- Each monitor reports its own brightness range (one of mine tops out at 50, not 100), and the script scales to it. Monitors that don't answer DDC/CI are skipped. Of my three, one didn't answer.
- Ctrl+C restores each monitor's original brightness. It waits for the COM port and reconnects if the USB link drops.
- To run it at login with no window, put a shortcut to `pythonw.exe "path\to\auto_brightness.py"` in `shell:startup`. Stop it from Task Manager (`pythonw.exe`) before re-flashing the ESP32, because it holds the COM port.
- Point the sensor at the room, not at the screens, or the monitors' own light feeds back into the reading.

## Limitations

- The thermostat, bulb and fridge need Wi-Fi. The thermostat and bulb also need Home Assistant, and the fridge needs an ntfy server.
- The monitor build only works while the PC is on and the script is running.
- All four were tested on a breadboard. There are no enclosures yet.

## Files

```
esp32_dumb_home/
  thermostat/  thermostat.ino, secrets.example.h
  bulb/        bulb.ino, secrets.example.h
  fridge/      fridge.ino, secrets.example.h
  monitor/     monitor.ino, auto_brightness.py, ddc_test.py
```
