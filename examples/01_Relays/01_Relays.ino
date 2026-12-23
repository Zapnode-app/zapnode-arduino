// 01_Relays: two relays switched from the Zapnode app.
// Wiring: relay module VCC -> 5V (VIN), GND -> GND, IN1 -> ZAP_PIN_RELAY1, IN2 -> ZAP_PIN_RELAY2:
//   ESP32 DevKit 26 / 27, ESP32-S2/S3 4 / 5, ESP32-C3 4 / 5, ESP32-C6 18 / 19,
//   ESP8266 NodeMCU/Wemos D1 (GPIO 5) / D2 (GPIO 4), Pico W GP16 / GP17. Change the two numbers below if you like.
// App (Customize): two Switch widgets. Fan: ON "FAN ON", OFF "FAN OFF", key "fan". Light: "LIGHT ON", "LIGHT OFF", key "light".
// Most relay modules are "active LOW" (LOW = relay ON). Set RELAY_ON_LEVEL to HIGH if yours is not.
// ESP32-C3 / C6: Tools > Partition Scheme > "Minimal SPIFFS (1.9MB APP with OTA)" (the default is too small there).
#include <Zapnode.h>
#include "secrets.h"

const int FAN_PIN = ZAP_PIN_RELAY1, LIGHT_PIN = ZAP_PIN_RELAY2;
const int RELAY_ON_LEVEL = LOW;

void relay(int pin, bool on) { digitalWrite(pin, on ? RELAY_ON_LEVEL : !RELAY_ON_LEVEL); }

void setup() {
  Serial.begin(115200);
  pinMode(FAN_PIN, OUTPUT);   relay(FAN_PIN, false);
  pinMode(LIGHT_PIN, OUTPUT); relay(LIGHT_PIN, false);
  if (RELAY_ON_LEVEL == LOW) {           // app "PIN n ON" then also switches these relays ON (no "reversed" tick)
    Zapnode.activeLow(FAN_PIN); Zapnode.activeLow(LIGHT_PIN);
  }
  Zapnode.setWiFi(WIFI_NAME, WIFI_PASS, SETUP_CODE);
  Zapnode.setServer(ZAP_HOST, ZAP_CA);
  Zapnode.onCommand("FAN",   [](bool on) { relay(FAN_PIN, on); });
  Zapnode.onCommand("LIGHT", [](bool on) { relay(LIGHT_PIN, on); });
  Zapnode.begin(ZAP_ID, ZAP_KEY);
  Zapnode.setState("FAN", false);       // the app shows both OFF after a restart
  Zapnode.setState("LIGHT", false);
}

void loop() {
  Zapnode.run();
}
