// 02_Sensor: send a reading every 10 s for a value widget and the 24 h graph.
// Wiring: LDR from 3V3 to the analog pin, 10k from the analog pin to GND. Analog pin (ZAP_PIN_ANALOG):
//   ESP32 DevKit 34, ESP32-S2/S3 1, ESP32-C3 3, ESP32-C6 2, ESP8266 A0, Pico W GP26 (ADC0).
// App (Customize): a Value or Gauge widget with key "light", unit "%".
// ESP32-C3 / C6: Tools > Partition Scheme > "Minimal SPIFFS (1.9MB APP with OTA)" (the default is too small there).
#include <Zapnode.h>
#include "secrets.h"

const int LDR_PIN = ZAP_PIN_ANALOG;

void setup() {
  Serial.begin(115200);
  Zapnode.setWiFi(WIFI_NAME, WIFI_PASS, SETUP_CODE);
  Zapnode.setServer(ZAP_HOST, ZAP_CA);
  Zapnode.begin(ZAP_ID, ZAP_KEY);
}

void loop() {
  Zapnode.run();
  Zapnode.every(10000, [] {
    int pct = (long)analogRead(LDR_PIN) * 100 / ZAP_ANALOG_MAX;
    Zapnode.send("light", pct);
  });
}
