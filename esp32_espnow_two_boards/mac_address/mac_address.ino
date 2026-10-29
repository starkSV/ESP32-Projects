// Step 1: flash this on EACH board and note the MAC it prints.
// Label the boards (tape + marker): Board 1 = sender, Board 2 = receiver.
// You only need Board 2's MAC, it goes into both sender sketches.

#include <WiFi.h>

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);  // the MAC isn't reliable until Wi-Fi is initialised
  delay(500);
}

void loop() {
  Serial.print("MAC: ");
  Serial.println(WiFi.macAddress());
  delay(2000);
}
