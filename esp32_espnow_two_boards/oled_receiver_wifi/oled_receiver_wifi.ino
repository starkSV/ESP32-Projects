// COEXISTENCE TEST, receiver (the board with the 1.3" OLED).
// Same as oled_receiver.ino, but it also joins your home Wi-Fi and shows the channel it is on.
// The screen redraws once a second, so a stalled link shows up as "last pkt Ns ago" counting up.
//
// Copy secrets.example.h to secrets.h and fill in your Wi-Fi details. The ESP32 only joins 2.4 GHz networks.
// The OLED never shows the name or password. secrets.h is gitignored, so never commit it.
// Set JOIN_WIFI to false to get the old behaviour (no network).
//
// Wiring is unchanged: OLED VCC -> 3V3, GND -> GND, SDA -> GPIO21, SCL -> GPIO22.

#include <WiFi.h>
#include <esp_now.h>
#include <Wire.h>
#include <U8g2lib.h>
#include "secrets.h"  // copy secrets.example.h to secrets.h and fill it in

const bool JOIN_WIFI = true;

U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);

struct __attribute__((packed)) Msg {
  uint8_t type;  // 1 = data, 2 = ack
  uint32_t seq;
  float temp;
  float hum;
};

volatile bool newData = false;
Msg latest;
uint8_t senderMac[6];
bool haveSender = false;
bool wifiOk = false;
bool haveReading = false;
float lastTemp = 0, lastHum = 0;
uint32_t received = 0;
uint32_t highest = 0;
uint32_t lastRxMs = 0;
uint32_t lastDraw = 0;

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  const uint8_t *mac = info->src_addr;
#else
void onRecv(const uint8_t *mac, const uint8_t *data, int len) {
#endif
  if (len != sizeof(Msg)) return;
  Msg m;
  memcpy(&m, data, sizeof(m));
  if (m.type != 1) return;
  latest = m;
  memcpy(senderMac, mac, 6);
  newData = true;
}

void showText(const char *text) {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(0, 12, text);
  u8g2.sendBuffer();
}

void draw() {
  char line[32];
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x10_tf);

  snprintf(line, sizeof(line), "Wi-Fi %s  ch %d",
           wifiOk ? "joined" : (JOIN_WIFI ? "FAILED" : "off"), WiFi.channel());
  u8g2.drawStr(0, 10, line);

  if (haveReading) {
    snprintf(line, sizeof(line), "T %.1fC  H %.1f%%", lastTemp, lastHum);
  } else {
    snprintf(line, sizeof(line), "no data yet");
  }
  u8g2.drawStr(0, 24, line);

  snprintf(line, sizeof(line), "rx %lu  miss %lu",
           (unsigned long)received, (unsigned long)(highest - received));
  u8g2.drawStr(0, 38, line);

  if (haveReading) {
    snprintf(line, sizeof(line), "last pkt %lus ago", (unsigned long)((millis() - lastRxMs) / 1000));
  } else {
    snprintf(line, sizeof(line), "last pkt -");
  }
  u8g2.drawStr(0, 52, line);
  u8g2.sendBuffer();
}

void setup() {
  Serial.begin(115200);
  u8g2.begin();
  showText(JOIN_WIFI ? "Joining Wi-Fi..." : "Wi-Fi off");

  WiFi.mode(WIFI_STA);
  if (JOIN_WIFI) {
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) delay(250);
    wifiOk = (WiFi.status() == WL_CONNECTED);
  } else {
    WiFi.disconnect();
  }
  Serial.printf("Wi-Fi %s, channel %d\n", wifiOk ? "joined" : "not joined", WiFi.channel());

  if (esp_now_init() != ESP_OK) {
    showText("ESP-NOW init failed");
    while (true) delay(1000);
  }
  esp_now_register_recv_cb(onRecv);
  draw();
}

void loop() {
  if (newData) {
    newData = false;
    Msg m = latest;

    // Ack first, so the screen work doesn't delay it.
    if (!haveSender) {
      esp_now_peer_info_t peer = {};
      memcpy(peer.peer_addr, senderMac, 6);
      peer.channel = 0;  // current channel
      peer.encrypt = false;
      esp_now_add_peer(&peer);
      haveSender = true;
    }
    Msg ack = {2, m.seq, 0, 0};
    esp_now_send(senderMac, (uint8_t *)&ack, sizeof(ack));

    if (m.seq < highest) {  // sender rebooted
      received = 0;
      highest = 0;
    }
    received++;
    if (m.seq > highest) highest = m.seq;
    lastTemp = m.temp;
    lastHum = m.hum;
    haveReading = true;
    lastRxMs = millis();
  }

  if (millis() - lastDraw >= 1000) {
    lastDraw = millis();
    draw();
  }
}
