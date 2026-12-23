// 03_Slider: an app slider sets LED brightness (or motor speed through a driver).
// Wiring: LED + 330R on the PWM pin (ZAP_PIN_PWM): ESP32 DevKit 25, ESP32-S2/S3 6, ESP32-C3 6,
//   ESP32-C6 20, ESP8266 D5 (GPIO 14), Pico W GP15.
// App (Customize): a Slider widget, min 0, max 255, command "BRIGHT {v}", key "bright".
// ESP32-C3 / C6: Tools > Partition Scheme > "Minimal SPIFFS (1.9MB APP with OTA)" (the default is too small there).
#include <Zapnode.h>
#include "secrets.h"

const int LED = ZAP_PIN_PWM;

void setup() {
  Serial.begin(115200);
  pinMode(LED, OUTPUT);
  Zapnode.setWiFi(WIFI_NAME, WIFI_PASS, SETUP_CODE);
  Zapnode.setServer(ZAP_HOST, ZAP_CA);
  Zapnode.onValue("BRIGHT", [](int v) { analogWrite(LED, constrain(v, 0, 255)); });
  Zapnode.begin(ZAP_ID, ZAP_KEY);
}

void loop() {
  Zapnode.run();
}
