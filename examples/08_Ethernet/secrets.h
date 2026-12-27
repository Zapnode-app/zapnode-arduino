// secrets.h: your settings. Keep this file only on your laptop, never share it.
// The app gives you ID, key and certificate: "+ Add device" (or Device settings > Encryption > ca.pem).
#pragma once
#define SETUP_CODE "CHANGE-ME-8-63"       // password of the local page http://<board IP>/, 8-63 characters
#define ZAP_HOST   "mqtt.zapnode.app"
#define ZAP_ID     "my-device"
#define ZAP_KEY    "KEY-FROM-THE-APP"
static const char ZAP_CA[] = R"PEM(
-----BEGIN CERTIFICATE-----
PASTE-ca.pem-HERE
-----END CERTIFICATE-----
)PEM";
