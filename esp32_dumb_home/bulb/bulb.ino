// ESP32 + BH1750: darkness-aware bulb, the simple version.
// Dark room  -> POST URL_ON  (Home Assistant turns the Tapo bulb on at 50%)
// Bright room -> POST URL_OFF (Home Assistant turns the bulb off)
//
// Libraries (Library Manager): "BH1750" by Christopher Laws
// Board: "ESP32 Dev Module". BH1750 on SDA = GPIO21, SCL = GPIO22, ADO to GND.
// secrets.h must define: WIFI_SSID, WIFI_PASS, URL_ON, URL_OFF

#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <BH1750.h>
#include "secrets.h"

// ---------- Settings you can change ----------
const bool CALIBRATE = true;    // true: measure dark and bulb lux at boot, set thresholds
// Fallback thresholds, used if CALIBRATE is false or the calibration fails.
// The bulb at 50% added about 40 lux at the sensor in my room. Keep the OFF
// threshold above that, or the bulb switches itself off with its own light.
float onBelow  = 20.0;          // lux: darker than this -> bulb ON
float offAbove = 70.0;          // lux: brighter than this -> bulb OFF
const unsigned long READ_MS       = 5000;    // one sensor read every 5 s
const int           READS         = 3;       // average 3 reads (15 s)
const unsigned long MIN_CHANGE_MS = 30000;   // never flip more often than this
// ---------------------------------------------

BH1750 meter(0x23);

int bulbOn = -1;                 // -1 unknown at boot, 0 off, 1 on
unsigned long lastRead = 0;
unsigned long lastChange = 0;
float sum = 0;
int n = 0;

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  unsigned long t = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t < 15000) delay(250);
}

bool post(const char* url) {
  connectWiFi();
  if (WiFi.status() != WL_CONNECTED) return false;
  HTTPClient http;
  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  int code = http.POST("{}");
  http.end();
  return code == 200;
}

// Average a few reads, skipping failed ones. Returns -1 if none were valid.
float readAvg(int count, unsigned long gapMs) {
  float s = 0;
  int ok = 0;
  for (int i = 0; i < count; i++) {
    float v = meter.readLightLevel();
    if (v >= 0) { s += v; ok++; }
    delay(gapMs);
  }
  return ok ? s / ok : -1;
}

// Needs: other lights off, room dark, sensor where it can see the bulb.
void calibrate() {
  Serial.println("CAL: bulb off, measuring the dark level...");
  if (!post(URL_OFF)) Serial.println("POST FAILED (off)");
  delay(15000);
  float dark = readAvg(5, 1000);

  Serial.println("CAL: bulb on, measuring the bulb's own light...");
  if (post(URL_ON)) { bulbOn = 1; lastChange = millis(); }
  else Serial.println("POST FAILED (on)");
  delay(15000);
  float lit = readAvg(5, 1000);

  float add = lit - dark;
  Serial.printf("CAL: dark %.1f lux, bulb on %.1f lux, bulb adds %.1f lux\n", dark, lit, add);

  if (dark < 0 || lit < 0 || add < 10) {
    Serial.println("CAL FAILED: sensor not seeing the bulb or the room is not dark. Using fallback thresholds.");
    return;
  }
  onBelow  = dark + 0.5  * add;   // well below the bulb's own light
  offAbove = dark + 1.75 * add;   // needs daylight worth 75% of the bulb on top of it
  Serial.printf("CAL: ON below %.1f lux, OFF above %.1f lux\n", onBelow, offAbove);
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  if (!meter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE)) {
    Serial.println("BH1750 not found, check the wiring");
  }
  connectWiFi();
  if (CALIBRATE) calibrate();
}

void loop() {
  if (millis() - lastRead < READ_MS) return;
  lastRead = millis();

  float lx = meter.readLightLevel();
  if (lx < 0) {
    Serial.println("READ ERROR (check the BH1750 connection)");
    return;
  }

  // Plot: Lux, Bulb (0 or 50 so it fits the lux scale), and the two thresholds
  Serial.printf("Lux:%.1f,Bulb:%d,OnBelow:%.0f,OffAbove:%.0f\n",
                lx, bulbOn == 1 ? 50 : 0, onBelow, offAbove);

  sum += lx;
  n++;
  if (n < READS) return;

  float avg = sum / n;
  sum = 0;
  n = 0;

  bool allowed = (bulbOn == -1) || (millis() - lastChange >= MIN_CHANGE_MS);
  if (!allowed) return;

  if (avg < onBelow && bulbOn != 1) {
    if (post(URL_ON)) { bulbOn = 1; lastChange = millis(); }
    else Serial.println("POST FAILED (on)");
  } else if (avg > offAbove && bulbOn != 0) {
    if (post(URL_OFF)) { bulbOn = 0; lastChange = millis(); }
    else Serial.println("POST FAILED (off)");
  }
}