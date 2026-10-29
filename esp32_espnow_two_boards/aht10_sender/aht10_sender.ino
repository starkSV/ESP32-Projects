// EXAMPLE 2, Board 1 (sender): AHT10 readings -> ESP-NOW, with a round-trip timer.
// Wiring: AHT10 VCC -> 3V3, GND -> GND, SDA -> GPIO21, SCL -> GPIO22.
// Libraries: Adafruit AHTX0 (it pulls in Adafruit BusIO and Unified Sensor).
// Replace receiverMac with Board 2's MAC from mac_address.ino.
//
// Serial output is CSV: seq,rtt_us  (or seq,lost when no ack came back in time).
// The ack is an app-level reply from the receiver, so this measures a ROUND TRIP,
// not one-way latency. A "lost" can be the data packet or the ack, so the receiver's
// OLED count is the cleaner measure of the data leg.

#include <WiFi.h>
#include <esp_now.h>
#include <Wire.h>
#include <Adafruit_AHTX0.h>

uint8_t receiverMac[] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};  // replace with the MAC of the receiver board (run mac_address.ino on it)

struct __attribute__((packed)) Msg {
  uint8_t type;  // 1 = data, 2 = ack
  uint32_t seq;
  float temp;
  float hum;
};

Adafruit_AHTX0 aht;
const uint32_t INTERVAL_MS = 500;

volatile bool ackFlag = false;
volatile uint32_t ackSeq = 0;
volatile uint32_t ackAt = 0;

uint32_t seq = 0;
uint32_t sentAt = 0;
uint32_t lastSend = 0;
bool waiting = false;

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
#else
void onRecv(const uint8_t *mac, const uint8_t *data, int len) {
#endif
  if (len != sizeof(Msg)) return;
  Msg m;
  memcpy(&m, data, sizeof(m));
  if (m.type == 2) {
    ackAt = micros();  // timestamp as early as possible
    ackSeq = m.seq;
    ackFlag = true;
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin();  // default SDA 21, SCL 22
  if (!aht.begin()) {
    Serial.println("AHT10 not found, check wiring");
    while (true) delay(1000);
  }

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    while (true) delay(1000);
  }
  esp_now_register_recv_cb(onRecv);

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, receiverMac, 6);
  peer.channel = 0;
  peer.encrypt = false;
  if (esp_now_add_peer(&peer) != ESP_OK) {
    Serial.println("Failed to add peer");
    while (true) delay(1000);
  }
  Serial.println("seq,rtt_us");
}

void loop() {
  if (ackFlag) {
    ackFlag = false;
    if (waiting && ackSeq == seq) {
      Serial.printf("%lu,%lu\n", (unsigned long)seq, (unsigned long)(ackAt - sentAt));
      waiting = false;
    }
  }

  if (millis() - lastSend >= INTERVAL_MS) {
    lastSend = millis();
    if (waiting) {
      Serial.printf("%lu,lost\n", (unsigned long)seq);  // previous packet never acked
    }
    sensors_event_t humidity, temp;
    aht.getEvent(&humidity, &temp);

    Msg m;
    m.type = 1;
    m.seq = ++seq;
    m.temp = temp.temperature;
    m.hum = humidity.relative_humidity;

    waiting = true;
    sentAt = micros();  // stamped right before sending, so sensor time isn't counted
    esp_now_send(receiverMac, (uint8_t *)&m, sizeof(m));
  }
}
