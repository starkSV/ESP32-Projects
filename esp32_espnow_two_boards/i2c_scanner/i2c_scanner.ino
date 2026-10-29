// I2C scanner: prints every I2C address that answers.
// It tries SDA=21/SCL=22 first, then the swapped order, so it also catches swapped wires.
// Expected: the AHT10 at 0x38 (some modules answer at 0x39), the 1.3" OLED at 0x3C.

#include <Wire.h>

void scan(int sda, int scl) {
  Wire.begin(sda, scl);
  Serial.printf("Scanning with SDA=%d SCL=%d\n", sda, scl);
  int found = 0;
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.printf("  found device at 0x%02X\n", addr);
      found++;
    }
  }
  if (found == 0) Serial.println("  nothing found");
  Wire.end();
}

void setup() {
  Serial.begin(115200);
  delay(1000);
}

void loop() {
  scan(21, 22);
  scan(22, 21);
  Serial.println("---");
  delay(3000);
}
