// EXAMPLE 2, Board 2 (receiver): shows the latest reading on the 1.3" OLED and
// sends an ack straight back so the sender can time the round trip.
// Wiring: OLED VCC -> 3V3, GND -> GND, SDA -> GPIO21, SCL -> GPIO22.
// Libraries: U8g2.
// The 1.3" panels are usually SH1106, not SSD1306. If the picture is shifted by a
// couple of pixels or has a noisy column, you have the wrong driver. This sketch
// uses SH1106. If nothing shows at all, run an I2C scan (usually address 0x3C).
//
// "miss" = highest sequence number seen minus packets received (the data leg only).
// If the sender reboots, the sequence restarts and the counters reset.

#include <WiFi.h>
#include <esp_now.h>
#include <Wire.h>
#include <U8g2lib.h>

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
uint32_t received = 0;
uint32_t highest = 0;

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

void draw(const Msg &m) {
  char line[32];
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_helvB12_tr);
  snprintf(line, sizeof(line), "Temp %.1f C", m.temp);
  u8g2.drawStr(0, 16, line);
  snprintf(line, sizeof(line), "Hum  %.1f %%", m.hum);
  u8g2.drawStr(0, 36, line);
  u8g2.setFont(u8g2_font_6x10_tf);
  snprintf(line, sizeof(line), "rx %lu  miss %lu",
           (unsigned long)received, (unsigned long)(highest - received));
  u8g2.drawStr(0, 58, line);
  u8g2.sendBuffer();
}

void setup() {
  Serial.begin(115200);
  u8g2.begin();
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(0, 12, "Waiting for data...");
  u8g2.sendBuffer();

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    while (true) delay(1000);
  }
  esp_now_register_recv_cb(onRecv);
}

void loop() {
  if (newData) {
    newData = false;
    Msg m = latest;

    // Ack first, so redrawing the screen doesn't inflate the round-trip time.
    if (!haveSender) {
      esp_now_peer_info_t peer = {};
      memcpy(peer.peer_addr, senderMac, 6);
      peer.channel = 0;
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

    draw(m);
  }
}
