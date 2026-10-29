// EXAMPLE 1, Board 1 (sender): BOOT button -> ESP-NOW packet.
// No wiring needed, the BOOT button is GPIO0 on the devkit.
// Don't hold BOOT while powering up or resetting (it's a strapping pin).
// Replace receiverMac with Board 2's MAC from mac_address.ino.

#include <WiFi.h>
#include <esp_now.h>

uint8_t receiverMac[] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};  // replace with the MAC of the receiver board (run mac_address.ino on it)

const int BUTTON_PIN = 0;
uint32_t presses = 0;
bool lastState = HIGH;
uint32_t lastChange = 0;

void setup() {
  Serial.begin(115200);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();  // no router, ever
  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    while (true) delay(1000);
  }

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, receiverMac, 6);
  peer.channel = 0;
  peer.encrypt = false;
  if (esp_now_add_peer(&peer) != ESP_OK) {
    Serial.println("Failed to add peer");
    while (true) delay(1000);
  }
  Serial.println("Ready. Press BOOT.");
}

void loop() {
  bool state = digitalRead(BUTTON_PIN);
  if (state != lastState && millis() - lastChange > 30) {  // 30 ms debounce
    lastChange = millis();
    lastState = state;
    if (state == LOW) {
      presses++;
      esp_err_t r = esp_now_send(receiverMac, (uint8_t *)&presses, sizeof(presses));
      Serial.printf("press %lu -> %s\n", (unsigned long)presses, r == ESP_OK ? "sent" : "send error");
    }
  }
}
