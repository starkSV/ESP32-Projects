// COEXISTENCE TEST, sender (the board with the AHT10).
// Same as aht10_sender.ino, with one addition: a CHANNEL setting.
//   CHANNEL = 0  -> leave the radio on its default channel (this is what the original sketch did).
//   CHANNEL = N  -> force the radio onto channel N (1 to 13). Use the channel shown on the receiver's OLED.
// The sender prints the channel it ends up on when it starts.
//
// Wiring is unchanged: AHT10 VCC -> 3V3, GND -> GND, SDA -> GPIO21, SCL -> GPIO22.
// Serial output is CSV: seq,rtt_us  (or seq,lost when no ack came back in time).

#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>
#include <Wire.h>
#include <Adafruit_AHTX0.h>

uint8_t receiverMac[] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};  // replace with the MAC of the receiver board (run mac_address.ino on it)

const uint8_t CHANNEL = 0;  // <-- set this to the receiver's channel for the fix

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
    ackAt = micros();
    ackSeq = m.seq;
    ackFlag = true;
  }
}

void setup() {
  Serial.begin(115200);
  Wire.begin();
  if (!aht.begin()) {
    Serial.println("AHT10 not found, check wiring");
    while (true) delay(1000);
  }

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  if (CHANNEL != 0) {
    esp_wifi_set_channel(CHANNEL, WIFI_SECOND_CHAN_NONE);
  }
  uint8_t primary;
  wifi_second_chan_t second;
  esp_wifi_get_channel(&primary, &second);
  Serial.printf("Channel: %d\n", primary);

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    while (true) delay(1000);
  }
  esp_now_register_recv_cb(onRecv);

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, receiverMac, 6);
  peer.channel = 0;  // 0 = send on the current channel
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
      Serial.printf("%lu,lost\n", (unsigned long)seq);
    }
    sensors_event_t humidity, temp;
    aht.getEvent(&humidity, &temp);

    Msg m;
    m.type = 1;
    m.seq = ++seq;
    m.temp = temp.temperature;
    m.hum = humidity.relative_humidity;

    waiting = true;
    sentAt = micros();
    esp_now_send(receiverMac, (uint8_t *)&m, sizeof(m));
  }
}
