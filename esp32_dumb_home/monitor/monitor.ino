// ESP32 + BH1750 as a USB light sensor for monitor auto-brightness.
// Prints one line per second over USB serial: LUX:43.3
// The PC script (auto_brightness.py) reads it and sets the monitor brightness.
// No Wi-Fi, no secrets. Board: "ESP32 Dev Module". Library: "BH1750" (Christopher Laws).
// BH1750 on SDA = GPIO21, SCL = GPIO22, ADO to GND. Point the sensor at the room,
// NOT at the monitor, or the screen's own light feeds back into the reading.

#include <Wire.h>
#include <BH1750.h>

BH1750 meter(0x23);

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  if (!meter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE)) {
    Serial.println("BH1750 not found, check the wiring");
  }
}

void loop() {
  float sum = 0;
  int ok = 0;
  for (int i = 0; i < 5; i++) {          // 5 reads over 1 s, averaged
    float v = meter.readLightLevel();
    if (v >= 0) { sum += v; ok++; }
    delay(200);
  }
  if (ok) Serial.printf("LUX:%.1f\n", sum / ok);
  else    Serial.println("READ ERROR (check the BH1750 connection)");
}
