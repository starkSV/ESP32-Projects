// Copy this file to secrets.h and fill in your own values.
// secrets.h is listed in .gitignore so it never ends up in the repo.

#pragma once

const char* WIFI_SSID  = "YOUR_WIFI_SSID";
const char* WIFI_PASS  = "YOUR_WIFI_PASSWORD";

// Two topics on the same ntfy server
const char* NTFY_ALERT_URL = "https://ntfy.example.com/filament-box";      // alerts only
const char* NTFY_LOG_URL   = "https://ntfy.example.com/filament-box-log";  // boot message + routine readings

const char* NTFY_TOKEN = "tk_your_publisher_token";  // write-only token with access to both topics
