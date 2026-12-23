// 04_LocalControl: two relays you can switch from the app, AND with no internet:
//   1) same WiFi: open http://<board IP>/ (or http://<ID>.local/) in the phone browser, log in with SETUP_CODE
//   2) Bluetooth (ESP32, ESP32-S3/C3/C6): the Zapnode app's Bluetooth button, name "Zapnode-<ID>"
// Bluetooth needs the library "NimBLE-Arduino" (2.x) and more flash:
//   Tools > Partition Scheme > "Minimal SPIFFS (1.9MB APP with OTA)". On ESP8266, ESP32-S2 and Pico W the BLE line is ignored.
// Type LOCAL in the Serial Monitor (or the app console) to see the board's local address.
// Wiring: relay IN1 -> ZAP_PIN_RELAY1, IN2 -> ZAP_PIN_RELAY2 (pin list per board: see 01_Relays).
// ESP32-C3 / C6: Tools > Partition Scheme > "Minimal SPIFFS (1.9MB APP with OTA)" (the default is too small there).
#define ZAPNODE_BLE            // remove this line if you don't want Bluetooth
#include <Zapnode.h>
#include "secrets.h"

const int FAN_PIN = ZAP_PIN_RELAY1, LIGHT_PIN = ZAP_PIN_RELAY2;
const int RELAY_ON_LEVEL = LOW;     // most relay modules switch ON with LOW
int brightness = 0;

void relay(int pin, bool on) { digitalWrite(pin, on ? RELAY_ON_LEVEL : !RELAY_ON_LEVEL); }

void setup() {
  Serial.begin(115200);
  pinMode(FAN_PIN, OUTPUT);   relay(FAN_PIN, false);
  pinMode(LIGHT_PIN, OUTPUT); relay(LIGHT_PIN, false);
  if (RELAY_ON_LEVEL == LOW) {           // app "PIN n ON" then also switches these relays ON (no "reversed" tick)
    Zapnode.activeLow(FAN_PIN); Zapnode.activeLow(LIGHT_PIN);
  }
  Zapnode.setWiFi(WIFI_NAME, WIFI_PASS, SETUP_CODE);   // SETUP_CODE is also the local login (8-63 characters)
  Zapnode.setServer(ZAP_HOST, ZAP_CA);
  // Zapnode.setLocal(true, "another-local-code");     // optional: a different code for local control
  // Zapnode.setLocal(false);                          // optional: no local page, no Bluetooth
  Zapnode.onCommand("FAN",   [](bool on) { relay(FAN_PIN, on); });
  Zapnode.onCommand("LIGHT", [](bool on) { relay(LIGHT_PIN, on); });
  Zapnode.onValue("DIM", [](int v) { brightness = constrain(v, 0, 100); });   // shown as a number box on the local page
  Zapnode.begin(ZAP_ID, ZAP_KEY);
  Zapnode.setState("FAN", false);
  Zapnode.setState("LIGHT", false);
}

void loop() {
  Zapnode.run();
}
