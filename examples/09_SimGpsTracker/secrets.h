// secrets.h: your settings. Keep this file only on your laptop, never share it.
// The app gives you ID, key and certificate: "+ Add device" (or Device settings > Encryption > ca.pem).
#pragma once
#define SIM_APN    "your.apn"             // from your mobile operator
#define SIM_USER   ""                     // most SIMs: empty
#define SIM_PASS   ""
#define SIM_PIN    ""                     // only if your SIM card asks for a PIN
#define ZAP_HOST   "mqtt.zapnode.app"
#define ZAP_ID     "my-device"
#define ZAP_KEY    "KEY-FROM-THE-APP"
static const char ZAP_CA[] = R"PEM(
-----BEGIN CERTIFICATE-----
PASTE-ca.pem-HERE
-----END CERTIFICATE-----
)PEM";
