// EXAMPLE 1, Board 2 (receiver): lights the WS2812 ring on each button packet.
// Wiring: ring DIN -> GPIO4, ring 5V -> VIN (the 5V pin), ring GND -> GND.
// If the ring flickers on 3.3V data, try a 330 ohm resistor in series with DIN
// and a 1000uF capacitor across the ring's 5V and GND. Only fix it if it misbehaves.
// Libraries: Adafruit NeoPixel.

#include <WiFi.h>
#include <esp_now.h>
#include <Adafruit_NeoPixel.h>

const int RING_PIN = 4;
const int NUM_LEDS = 8;
Adafruit_NeoPixel ring(NUM_LEDS, RING_PIN, NEO_GRB + NEO_KHZ800);

volatile bool pressFlag = false;
volatile uint32_t pressId = 0;
volatile uint32_t received = 0;

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
#else
void onRecv(const uint8_t *mac, const uint8_t *data, int len) {
#endif
  if (len != sizeof(uint32_t)) return;
  uint32_t id;
  memcpy(&id, data, sizeof(id));
  pressId = id;
  received++;
  pressFlag = true;
}

void setup() {
  Serial.begin(115200);
  ring.begin();
  ring.setBrightness(40);  // keeps current draw low
  ring.clear();
  ring.show();

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    while (true) delay(1000);
  }
  esp_now_register_recv_cb(onRecv);
  Serial.println("Waiting for button presses.");
}

void loop() {
  if (pressFlag) {
    pressFlag = false;
    Serial.printf("press id %lu, packets received so far: %lu\n",
                  (unsigned long)pressId, (unsigned long)received);
    ring.fill(ring.Color(0, 255, 0));
    ring.show();
    delay(1500);
    ring.clear();
    ring.show();
  }
}
