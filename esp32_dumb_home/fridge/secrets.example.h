// Copy this file to secrets.h and fill it in. Never commit secrets.h.
#pragma once

#define WIFI_SSID "SSID"
#define WIFI_PASS "password"

// Your ntfy topic URL. On the public ntfy.sh, pick a long random topic name.
#define NTFY_URL  "https://ntfy.example.com/fridge"

// Only if your ntfy server requires login (a self-hosted one usually does).
// Use ONE of these and delete the other. Best: a user that can only write to this topic.
#define NTFY_USER "fridgebot"
#define NTFY_PASS "password"
// #define NTFY_TOKEN "tk_your_token_here"
