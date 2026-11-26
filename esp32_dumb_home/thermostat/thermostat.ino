// ESP32 + AHT10 thermostat for one dumb plug (AC in summer, heater in winter).
// Reads the room, decides on/off with hysteresis, POSTs to Home Assistant webhooks.
//
// Put your Wi-Fi details and webhook URLs in secrets.h (copy secrets.example.h).
// Libraries (Library Manager): Adafruit AHTX0 (it pulls in Adafruit Unified Sensor and BusIO).
// Board: "ESP32 Dev Module". AHT10 on SDA = GPIO21, SCL = GPIO22, VCC = 3V3.

#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <Adafruit_AHTX0.h>
#include "secrets.h"   // WIFI_SSID, WIFI_PASS, URL_ON, URL_OFF

// Reference OLED: only for showing the readings on the desk, the thermostat doesn't need it.
#define USE_OLED 0     // 1 = show readings on an I2C OLED (needs the U8g2 library), 0 = no display
#define OLED_SH1106 1  // 1 = SH1106 (common on 1.3" modules), 0 = SSD1306 (common on 0.96").
                       // If the picture looks shifted or has noise on one edge, flip this.

#if USE_OLED
#include <U8g2lib.h>   // Library Manager: "U8g2" by olikraus
#if OLED_SH1106
U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);
#else
U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);
#endif
#endif

// ---------- Settings you change ----------
// MODE: true = cooling (AC), false = heating (heater). This is the one line you change per season.
const bool COOL_MODE = true;

// Cooling: turn ON at or above ON_TEMP, turn OFF at or below OFF_TEMP (OFF_TEMP < ON_TEMP).
// Heating: turn ON at or below ON_TEMP, turn OFF at or above OFF_TEMP (OFF_TEMP > ON_TEMP).
const float ON_TEMP  = 25.0;
const float OFF_TEMP = 24.0;

const unsigned long MIN_OFF_MS = 5UL * 60UL * 1000UL;        // wait after turning off (also applies after a reboot)
const unsigned long MAX_ON_MS  = 4UL * 60UL * 60UL * 1000UL; // safety: force off after this long, then lock out
const unsigned long LOCKOUT_MS = 30UL * 60UL * 1000UL;       // how long to stay off after the max-on cut
const bool DRY_RUN = false;  // true = print decisions only, no POSTs. Set false to go live.
// ------------------------------------------

const unsigned long READ_EVERY_MS = 10UL * 1000UL;
const int AVG_N = 6;  // average of the last 6 readings, about one minute

Adafruit_AHTX0 aht;
float samples[AVG_N];
int sampleCount = 0;
int sampleIdx = 0;

bool plugOn = false;
unsigned long lastChangeMs = 0;
unsigned long onSinceMs = 0;
unsigned long lockoutUntilMs = 0;
unsigned long lastReadMs = 0;

void connectWifi() {
  if (WiFi.status() == WL_CONNECTED) return;
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(250);
}

bool post(const char* url) {
  if (DRY_RUN) return true;
  connectWifi();
  if (WiFi.status() != WL_CONNECTED) return false;
  HTTPClient http;
  http.begin(url);
  int code = http.POST("");
  http.end();
  return code >= 200 && code < 300;
}

float averageTemp(float t) {
  samples[sampleIdx] = t;
  sampleIdx = (sampleIdx + 1) % AVG_N;
  if (sampleCount < AVG_N) sampleCount++;
  float sum = 0;
  for (int i = 0; i < sampleCount; i++) sum += samples[i];
  return sum / sampleCount;
}

bool wantOn(float t) {
  return COOL_MODE ? (t >= ON_TEMP) : (t <= ON_TEMP);
}
bool wantOff(float t) {
  return COOL_MODE ? (t <= OFF_TEMP) : (t >= OFF_TEMP);
}

void setPlug(bool on) {
  // Only record the new state if the POST worked, so a failed POST is retried next loop.
  if (post(on ? URL_ON : URL_OFF)) {
    plugOn = on;
    lastChangeMs = millis();
    if (on) onSinceMs = millis();
  }
}

// Reference display only: shows the readings and the decision so a photo can show them.
#if USE_OLED
void drawDisplay(float temp, float rh) {
  char line[24];
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_8x13B_tf);
  snprintf(line, sizeof(line), "Temp %.1f C", temp);
  u8g2.drawStr(0, 13, line);
  snprintf(line, sizeof(line), "Hum  %.0f %%", rh);
  u8g2.drawStr(0, 28, line);
  snprintf(line, sizeof(line), "%s: %s", COOL_MODE ? "AC" : "Heater", plugOn ? "ON" : "OFF");
  u8g2.drawStr(0, 43, line);
  snprintf(line, sizeof(line), "on %.0f / off %.0f%s", ON_TEMP, OFF_TEMP, DRY_RUN ? " dry" : "");
  u8g2.drawStr(0, 58, line);
  u8g2.sendBuffer();
}
#else
void drawDisplay(float, float) {}  // no display: does nothing
#endif

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
#if USE_OLED
  u8g2.begin();  // reference OLED; if it isn't connected the thermostat still runs
#endif
  if (!aht.begin()) {
    Serial.println("AHT10 not found, check wiring");
    while (true) delay(1000);
  }
  connectWifi();
  // Start from a known state: tell the plug "off" once at boot, so the ESP32 and the plug agree.
  // setPlug(false) also starts the minimum off time, which protects the compressor after a reboot.
  setPlug(false);
  if (!plugOn) lastChangeMs = millis();  // if the boot POST failed, still start the off timer
}

void loop() {
  if (millis() - lastReadMs < READ_EVERY_MS) return;
  lastReadMs = millis();

  sensors_event_t humidity, temp;
  aht.getEvent(&humidity, &temp);
  float avg = averageTemp(temp.temperature);

  unsigned long now = millis();

  if (plugOn) {
    if (wantOff(avg)) {
      setPlug(false);
    } else if (now - onSinceMs >= MAX_ON_MS) {
      setPlug(false);                    // safety cut: a wrong MODE or a stuck loop ends here
      lockoutUntilMs = now + LOCKOUT_MS;
    }
  } else {
    bool offLongEnough = (now - lastChangeMs) >= MIN_OFF_MS;
    bool lockedOut = (long)(lockoutUntilMs - now) > 0;
    if (wantOn(avg) && offLongEnough && !lockedOut) setPlug(true);
  }

  drawDisplay(avg, humidity.relative_humidity);

  // Serial Plotter format: label:value pairs on one line.
  // Plug is drawn just above ON_TEMP when on and just below OFF_TEMP when off, so it shares the temperature scale.
  float plugLevel = plugOn ? (ON_TEMP + 1.0) : (OFF_TEMP - 1.0);
  Serial.print("Temp:");   Serial.print(avg, 2);
  Serial.print(",PlugState:");  Serial.print(plugLevel, 2);
  Serial.print(",On:");    Serial.print(ON_TEMP, 1);
  Serial.print(",Off:");   Serial.println(OFF_TEMP, 1);
}