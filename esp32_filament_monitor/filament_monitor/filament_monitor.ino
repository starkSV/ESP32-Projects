// Filament box humidity monitor
// ESP32 + AHT10 -> ntfy alerts
//
// Two ntfy topics:
//   - Alert topic: only the two alerts below (with sound)
//   - Log topic:   boot message + a silent reading every REPORT_INTERVAL_MS
//
// Two alerts:
//   - Fast rise  (RH jumps quickly)            -> "Lid might be open"
//   - Slow drift (RH stays above a threshold)  -> "Silica gel looks spent"
//
// Wiring (AHT10 -> ESP32 NodeMCU):
//   VIN -> 3V3
//   GND -> GND
//   SDA -> GPIO21
//   SCL -> GPIO22
//
// Libraries: Adafruit AHTX0 (pulls in Adafruit BusIO + Unified Sensor)
// Board: ESP32 Dev Module

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <Adafruit_AHTX0.h>

// Wi-Fi and ntfy credentials live in secrets.h (same folder, not committed to Git).
// Copy secrets.example.h to secrets.h and fill it in.
#include "secrets.h"

// ---------- Tuning (set these from your own baseline) ----------
const unsigned long READ_INTERVAL_MS = 60UL * 1000;  // one reading per minute
const int   WINDOW_MIN       = 10;    // look-back window for a fast rise, in readings (minutes)
const float FAST_RISE_DELTA  = 5.0;   // %RH rise within the window = lid open
const float SLOW_THRESHOLD   = 40.0;  // %RH that means the gel is spent (set a few points above baseline)
const int   SLOW_CONFIRM     = 15;    // readings in a row above threshold before alerting
const float HYSTERESIS       = 2.0;   // must drop this far below threshold to re-arm
const unsigned long ALERT_COOLDOWN_MS = 60UL * 60 * 1000;  // 1 hour between repeat alerts
const unsigned long REPORT_INTERVAL_MS = 10UL * 60 * 1000;  // silent reading to ntfy every 10 min (0 = off)

// ---------- State ----------
Adafruit_AHTX0 aht;

float history[WINDOW_MIN + 1];
int histCount = 0;
int histHead  = 0;

int  aboveCount     = 0;
bool silicaAlerted  = false;
bool lidAlertedOnce = false;
unsigned long lastLidAlert = 0;
unsigned long lastRead     = 0;
unsigned long lastReport   = 0;

// ---------- Helpers ----------
void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Wi-Fi");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(WiFi.status() == WL_CONNECTED ? " connected" : " failed");
}

// url = NTFY_ALERT_URL for alerts, NTFY_LOG_URL for routine readings
bool sendNtfy(const char* url, const String& title, const String& msg, const char* tags, int priority) {
  connectWiFi();
  if (WiFi.status() != WL_CONNECTED) return false;

  WiFiClientSecure client;
  client.setInsecure();  // skips certificate check; swap in setCACert() with ISRG Root X1 if you want strict TLS

  HTTPClient http;
  if (!http.begin(client, url)) return false;
  http.addHeader("Authorization", String("Bearer ") + NTFY_TOKEN);
  http.addHeader("Title", title);
  http.addHeader("Tags", tags);
  http.addHeader("Priority", String(priority));
  int code = http.POST(msg);
  http.end();

  Serial.printf("ntfy -> HTTP %d\n", code);
  return code >= 200 && code < 300;
}

void pushReading(float rh) {
  history[histHead] = rh;
  histHead = (histHead + 1) % (WINDOW_MIN + 1);
  if (histCount < WINDOW_MIN + 1) histCount++;
}

float oldestReading() {
  // Before the buffer fills, the oldest value sits at index 0.
  return (histCount < WINDOW_MIN + 1) ? history[0] : history[histHead];
}

bool lidAlertRecent() {
  return lidAlertedOnce && (millis() - lastLidAlert < ALERT_COOLDOWN_MS);
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  delay(500);
  Wire.begin(21, 22);

  if (!aht.begin()) {
    Serial.println("AHT10 not found - check wiring");
    while (true) delay(1000);
  }

  connectWiFi();

  sensors_event_t humidity, temp;
  aht.getEvent(&humidity, &temp);
  pushReading(humidity.relative_humidity);

  sendNtfy(NTFY_LOG_URL, "Filament monitor online",
           String("Box: ") + String(humidity.relative_humidity, 1) + "% RH, " +
           String(temp.temperature, 1) + " C",
           "white_check_mark", 2);

  Serial.println("uptime_min,rh,temp_c");
  lastRead = millis();
}

// ---------- Loop ----------
void loop() {
  if (millis() - lastRead < READ_INTERVAL_MS) return;
  lastRead = millis();

  sensors_event_t humidity, temp;
  aht.getEvent(&humidity, &temp);
  float rh = humidity.relative_humidity;
  pushReading(rh);

  // CSV line for logging over serial
  Serial.printf("%lu,%.1f,%.1f\n", millis() / 60000, rh, temp.temperature);

  // Silent periodic reading (priority 1 = no sound/vibration), so the ntfy app works as a log
  if (REPORT_INTERVAL_MS > 0 && millis() - lastReport >= REPORT_INTERVAL_MS) {
    if (sendNtfy(NTFY_LOG_URL, "Filament box reading",
                 String(millis() / 60000) + " min: " + String(rh, 1) + "% RH, " +
                 String(temp.temperature, 1) + " C",
                 "bar_chart", 1)) {
      lastReport = millis();
    }
  }

  // 1) Fast rise -> lid probably open
  float rise = rh - oldestReading();
  if (histCount >= 2 && rise >= FAST_RISE_DELTA && !lidAlertRecent()) {
    if (sendNtfy(NTFY_ALERT_URL, "Filament box: lid might be open",
                 String("Humidity rose ") + String(rise, 1) + " points in the last " +
                 String(histCount - 1) + " min (now " + String(rh, 1) + "% RH)",
                 "warning", 4)) {
      lidAlertedOnce = true;
      lastLidAlert = millis();
    }
  }

  // 2) Slow drift above threshold -> silica gel spent
  if (rh >= SLOW_THRESHOLD) {
    aboveCount++;
  } else if (rh < SLOW_THRESHOLD - HYSTERESIS) {
    aboveCount = 0;
    silicaAlerted = false;  // re-arm once the box is dry again
  }

  if (aboveCount >= SLOW_CONFIRM && !silicaAlerted && !lidAlertRecent()) {
    if (sendNtfy(NTFY_ALERT_URL, "Filament box: silica gel looks spent",
                 String("Humidity has stayed above ") + String(SLOW_THRESHOLD, 0) +
                 "% for " + String(aboveCount) + " min (now " + String(rh, 1) + "% RH)",
                 "droplet", 3)) {
      silicaAlerted = true;
    }
  }
}