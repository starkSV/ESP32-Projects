// ESP32 + DS18B20 fridge alarm: watches the fridge temperature and pushes an ntfy alert
// when it stays too warm, plus a "back to normal" message when it recovers.
//
// Libraries (Library Manager): OneWire (Paul Stoffregen), DallasTemperature (Miles Burton).
// Board: "ESP32 Dev Module".
// Wiring: probe red to 3V3, black to GND, yellow (data) to GPIO4,
//         and a 4.7k resistor between data (GPIO4) and 3V3. Check your probe's wire colours.
// Put your Wi-Fi details and ntfy URL in secrets.h (copy secrets.example.h).

#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include "secrets.h"   // WIFI_SSID, WIFI_PASS, NTFY_URL

// ---------- Settings you change ----------
const int ONE_WIRE_PIN = 4;

const float WARM_C    = 8.0;   // alert if the averaged temperature stays at or above this
const float RECOVER_C = 6.0;   // send "back to normal" once it's at or below this
const bool DEMO = false;    // true = fast timings for a short test, false = real fridge timings

// How long it must stay warm before alerting, and how often it repeats while still warm.
const unsigned long WARM_FOR_MS = DEMO ? 60UL * 1000UL      : 10UL * 60UL * 1000UL;
const unsigned long REPEAT_MS   = DEMO ? 2UL * 60UL * 1000UL : 30UL * 60UL * 1000UL;

const bool DRY_RUN = false;  // true = print alerts only, no POSTs. false = send real pushes.
// ------------------------------------------

const unsigned long READ_EVERY_MS = DEMO ? 5UL * 1000UL : 30UL * 1000UL;
const int AVG_N = 4;                // average of the last 4 readings, about two minutes
const int MAX_BAD_READS = 5;        // consecutive failed reads before a "probe disconnected" alert

OneWire oneWire(ONE_WIRE_PIN);
DallasTemperature sensors(&oneWire);

float samples[AVG_N];
int sampleCount = 0;
int sampleIdx = 0;

unsigned long lastReadMs = 0;
unsigned long warmSinceMs = 0;      // 0 = not currently warm
unsigned long lastAlertMs = 0;
bool alerting = false;
int badReads = 0;
bool probeAlertSent = false;

void connectWifi() {
  if (WiFi.status() == WL_CONNECTED) return;
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(250);
}

// Sends a push to your ntfy topic. Returns true if it worked.
bool notify(const char* title, const String& body, const char* priority, const char* tags) {
  Serial.print("NOTIFY: "); Serial.print(title); Serial.print(" | "); Serial.println(body);
  if (DRY_RUN) return true;
  connectWifi();
  if (WiFi.status() != WL_CONNECTED) return false;

  HTTPClient http;
  WiFiClientSecure secureClient;
  WiFiClient plainClient;
  if (String(NTFY_URL).startsWith("https")) {
    secureClient.setInsecure();   // skips the certificate check; fine on your own LAN, mention it if you publish this
    http.begin(secureClient, NTFY_URL);
  } else {
    http.begin(plainClient, NTFY_URL);
  }
  http.setUserAgent("esp32-fridge-alarm/1.0");   // some servers refuse the ESP32's default user agent
// A self-hosted ntfy that needs login: define NTFY_USER + NTFY_PASS (basic auth)
// or NTFY_TOKEN (bearer token) in secrets.h. Define only one of them.
#ifdef NTFY_USER
  http.setAuthorization(NTFY_USER, NTFY_PASS);
#endif
#ifdef NTFY_TOKEN
  http.addHeader("Authorization", String("Bearer ") + NTFY_TOKEN);
#endif
  http.addHeader("Title", title);
  http.addHeader("Priority", priority);
  http.addHeader("Tags", tags);
  int code = http.POST(body);
  Serial.printf("ntfy HTTP code: %d (200 = sent; negative = could not connect)\n", code);
  if (code < 200 || code >= 300) Serial.println(http.getString());   // ntfy explains the error here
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

void setup() {
  Serial.begin(115200);
  sensors.begin();
  connectWifi();
}

void loop() {
  if (millis() - lastReadMs < READ_EVERY_MS) return;
  lastReadMs = millis();
  unsigned long now = millis();

  sensors.requestTemperatures();
  float t = sensors.getTempCByIndex(0);

  // A disconnected probe reads -127. Count it, and alert once if it keeps failing.
  if (t == DEVICE_DISCONNECTED_C) {
    badReads++;
    if (badReads >= MAX_BAD_READS && !probeAlertSent) {
      if (notify("Fridge probe problem", "The fridge probe is not reading. Check the wiring.", "high", "warning"))
        probeAlertSent = true;
    }
    Serial.println("Fridge:nan");
    return;
  }
  badReads = 0;
  probeAlertSent = false;

  float avg = averageTemp(t);

  if (avg >= WARM_C) {
    if (warmSinceMs == 0) warmSinceMs = now;
    bool warmLongEnough = (now - warmSinceMs) >= WARM_FOR_MS;
    bool dueForAlert = !alerting || (now - lastAlertMs) >= REPEAT_MS;
    if (warmLongEnough && dueForAlert) {
      String body = "Fridge is at " + String(avg, 1) + " C and has been warm for a while.";
      if (notify("Fridge too warm", body, "high", "warning")) {
        alerting = true;
        lastAlertMs = now;
      }
    }
  } else {
    warmSinceMs = 0;  // dropped below the warm limit, so the countdown starts over
    if (alerting && avg <= RECOVER_C) {
      String body = "Fridge is back to " + String(avg, 1) + " C.";
      if (notify("Fridge back to normal", body, "default", "white_check_mark"))
        alerting = false;
    }
  }

  // Serial Plotter format: label:value pairs on one line.
  Serial.print("Fridge:"); Serial.print(avg, 2);
  Serial.print(",Warm:");  Serial.print(WARM_C, 1);
  Serial.print(",Recover:"); Serial.println(RECOVER_C, 1);
}