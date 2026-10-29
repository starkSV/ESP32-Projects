# ESP32 ESP-NOW: two boards, no router

Small experiments with ESP-NOW, Espressif's connectionless protocol that lets one ESP32 send packets straight to another by hardware address. There is no router or access point in the path, and neither board joins a Wi-Fi network in the main examples.

There are two builds on the same pair of ESP32s, plus a test of what happens when the receiver also joins your home Wi-Fi:

1. **Button to ring.** The BOOT button on one board lights a WS2812 LED ring on the other.
2. **Sensor to display.** An AHT10 on one board sends temperature and humidity, and an OLED on the other board shows them with a received count and a missed count.
3. **Wi-Fi coexistence.** The same sensor-to-display build, with the receiver joined to a router and the sender's channel set by hand.

You only have two boards, so the builds are run one after the other, not together.

## Sketches

Each sketch lives in its own folder. The Arduino IDE compiles every `.ino` file in a folder together, so putting two of them side by side causes duplicate `setup()` and `loop()` errors.

| Folder | Runs on | What it does |
|---|---|---|
| `mac_address` | either board | Prints the board's MAC address over serial |
| `button_sender` | sender | Sends a packet on each BOOT button press |
| `ring_receiver` | receiver | Lights the LED ring on each packet |
| `aht10_sender` | sender | Sends AHT10 readings every 500 ms and times the round trip from the receiver's ack |
| `oled_receiver` | receiver | Shows the latest reading, packets received and packets missed, and sends an ack for each packet |
| `aht10_sender_channel` | sender | Same as `aht10_sender`, with a `CHANNEL` setting |
| `oled_receiver_wifi` | receiver | Same as `oled_receiver`, but joins Wi-Fi and shows its channel and the age of the last packet |
| `i2c_scanner` | either board | Lists the I2C addresses that answer, trying both SDA/SCL orders |

## Hardware

- 2x ESP32 dev boards (30-pin NodeMCU style, CP2102 USB chip), each powered over USB
- Build 1: the onboard BOOT button and a WS2812 ring (8 LEDs)
- Build 2: an AHT10 temperature and humidity module, and a 1.3" 128x64 I2C OLED (usually SH1106)
- Breadboard, jumper wires and header pins. Solder the header pins onto the AHT10 and the OLED.

## Wiring

**Ring (receiver board)**

| Ring pin | ESP32 pin |
|---|---|
| DI | GPIO4 |
| 5V | VIN |
| GND | GND |
| DO | not connected |

**AHT10 (sender board) and OLED (receiver board)**

| Module pin | ESP32 pin |
|---|---|
| VCC / VIN | 3V3 |
| GND | GND |
| SDA | GPIO21 |
| SCL / SCK | GPIO22 |

Pin order differs between modules (the OLED here reads `VCC GND SCK SDA`, the AHT10 reads `SDA SCL GND VIN`). Check the labels on your board before powering it.

The BOOT button needs no wiring. It is a strapping pin, so don't hold it while powering up or resetting.

## Libraries (Arduino IDE / Library Manager)

- Adafruit NeoPixel (ring)
- Adafruit AHTX0, with its dependencies Adafruit BusIO and Adafruit Unified Sensor (AHT10)
- U8g2 (OLED)

## Setup

1. **Find the receiver's MAC.** Flash `mac_address` on the board that will be the receiver, open the serial monitor at 115200 baud and note the address.
2. **Put it in the sender sketches.** In `button_sender`, `aht10_sender` and `aht10_sender_channel`, replace the placeholder in `receiverMac` with the receiver's MAC.
3. **Build 1.** Flash `ring_receiver` on the receiver and `button_sender` on the sender, then press BOOT on the sender.
4. **Build 2.** Flash `oled_receiver` on the receiver and `aht10_sender` on the sender. The OLED shows `Waiting for data...` until the first packet arrives. The sender's serial monitor prints `seq,rtt_us`.
5. **Coexistence test.** In `oled_receiver_wifi`, copy `secrets.example.h` to `secrets.h` and fill in your 2.4 GHz Wi-Fi details. Flash it on the receiver. The OLED shows the channel it joined. Then set `CHANNEL` in `aht10_sender_channel` to that channel and flash the sender. `CHANNEL = 0` leaves the sender on its default channel.

`secrets.h` is listed in `.gitignore`. Never commit it.

## How it works

The sender addresses the receiver by MAC. Reading packets are 13 bytes: a type, a sequence number, the temperature and the humidity. Button packets are 4 bytes, a press counter.

The receiver acknowledges each reading with a packet of its own. The sender timestamps right before sending and again when the ack arrives, so the number it prints is a **round trip**, not a one-way time. A `lost` line means no ack came back in time, which can be the reading or the ack.

The OLED's **miss** count is the highest sequence number seen minus the packets received. It only counts gaps before the last packet that arrived, and it resets if the sender reboots.

The sketches handle both ESP32 Arduino core 2.x and 3.x receive-callback signatures.

## What I saw

All of this is from one pair of boards and one router in one house, with the boards a few inches apart unless noted. These are observations, not benchmarks.

- **Button to ring:** 50 presses sent and 50 received, with matching counts on both serial monitors.
- **Sensor to display:** the miss counter stayed at 0 with the boards on the desk, one wall apart and two walls apart. The runs weren't timed, so the received counts differ from run to run.
- **Round trip:** about 2.2 to 2.9 ms in short stretches of console output, with the receiver on Wi-Fi and both boards on the same channel.
- **Matching channels, receiver on Wi-Fi:** my router is on channel 1, the same as the sender's default. The OLED showed `rx 314 miss 0`.
- **Forced mismatch:** with the sender set to channel 6 and the receiver on channel 1, the OLED showed `rx 376 miss 317` about 690 packets in (roughly 46% of the data packets). Most acks were lost, and round trips ran from about 2 ms up to about 27 ms. The loss wasn't steady: an earlier snapshot showed `rx 200 miss 70`.

**Not tested:** encryption (the sketches send unencrypted), heavy Wi-Fi traffic alongside the link, a router that changes channel on its own, the sender joining Wi-Fi as well, several senders to one receiver, one-way latency, and anything outdoors or beyond two walls.

## Troubleshooting

| Symptom | Likely cause |
|---|---|
| `AHT10 not found, check wiring` | Header pins that are only pushed through the holes, or SDA and SCL crossed. Solder the pins and run `i2c_scanner`; it tries both pin orders and the AHT10 answers at `0x38`. |
| OLED blank, but `i2c_scanner` finds `0x3C` | Wrong driver. These sketches use SH1106 (`U8G2_SH1106_128X64_NONAME_F_HW_I2C`). For an SSD1306 panel, change the U8g2 constructor. |
| OLED picture shifted or a noisy column | SH1106 panel driven as SSD1306, or the reverse. |
| Ring flickers or shows random colours | 3.3V data into a 5V ring. Put a 330 ohm resistor in series with DI and a 1000 uF capacitor across the ring's 5V and GND. |
| Receiver joined Wi-Fi and `rx` stops rising | The sender is on a different channel from the receiver. Set `CHANNEL` in `aht10_sender_channel` to the channel the OLED shows. |
| `Wi-Fi FAILED` on the OLED | Wrong name or password in `secrets.h`, or a 5 GHz-only network. The ESP32 needs 2.4 GHz. |
| Nothing arrives at all | The sender's `receiverMac` isn't the receiver's address. Re-run `mac_address` on the receiver. |
| Upload hangs at "Connecting..." | Hold the BOOT button until it starts writing, then release it. |

## Notes

- ESP-NOW runs on the ESP32's Wi-Fi radio. The main sketches never join a network (they call `WiFi.disconnect()`), so no router or access point is involved. `oled_receiver_wifi` is the exception.
- The packet size is a documented protocol limit: 250 bytes for ESP-NOW v1.0 and 1470 bytes for v2.0. See Espressif's [ESP-NOW reference](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/network/esp_now.html). The packets here are far smaller.
- Tested with Arduino IDE 2.3.10 and the `ESP32 Dev Module` board.

## Licence

MIT
