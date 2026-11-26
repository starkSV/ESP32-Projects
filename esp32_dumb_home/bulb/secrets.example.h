// Copy this file to secrets.h and fill it in. Never commit secrets.h.
#pragma once

#define WIFI_SSID "SSID"
#define WIFI_PASS "password"

// Home Assistant webhooks that turn the bulb on (at 50%) and off (see the README).
// Use long random webhook IDs: anyone on your LAN who knows one can trigger it.
#define URL_ON  "http://HOME_ASSISTANT_IP:8123/api/webhook/LONG_RANDOM_ID_ON"
#define URL_OFF "http://HOME_ASSISTANT_IP:8123/api/webhook/LONG_RANDOM_ID_OFF"
