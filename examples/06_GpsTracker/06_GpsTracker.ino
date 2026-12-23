// 06_GpsTracker: a GPS tracker on the Zapnode map: live position, route, trips, theft lock.
// Based on a tracker that was tested with a NEO-6M; this example itself has not run on a board yet.
//
// Parts: ESP32 board (also ESP8266 / Pico W, see the pins below) + NEO-6M GPS module (or any GPS that sends NMEA at 9600 baud) + optional relay (theft lock).
// Internet: WiFi, or a phone hotspot in the vehicle. (A SIM800 version comes with SIM support in a later library.)
// Library: "TinyGPSPlus" by Mikal Hart (Library Manager).
// Wiring: GPS VCC -> 3V3 (or 5V if your module has a regulator), GND -> GND, GPS TX -> board RX pin, GPS RX -> board TX pin:
//   ESP32 / S2 / S3 RX 16 / TX 17, ESP32-C3 RX 7 / TX 10, ESP32-C6 RX 4 / TX 5 (Serial1), ESP8266 NodeMCU RX D7 (GPIO 13) / TX D8 (GPIO 15) (software serial), Pico W RX GP1 / TX GP0 (Serial1).
//   Theft relay IN -> ZAP_PIN_RELAY1 (ESP32 GPIO 26). Put the GPS antenna where it sees the sky.
// App: + Add device > GPS tracker. Commands: LOC (position now), THEFT ON / THEFT OFF.
// ESP32-C3 / C6: Tools > Partition Scheme > "Minimal SPIFFS (1.9MB APP with OTA)" (the default is too small there).
#include <Zapnode.h>
#include <TinyGPSPlus.h>
#include "secrets.h"

const int GPS_BAUD = 9600;
const int THEFT_PIN = ZAP_PIN_RELAY1;
const float MOVING_KMH = 5;            // faster than this = moving
TinyGPSPlus gps;
#if defined(CONFIG_IDF_TARGET_ESP32C3)
  const int GPS_RX = 7, GPS_TX = 10;
  HardwareSerial& gpsSerial = Serial1;
#elif defined(CONFIG_IDF_TARGET_ESP32C6)
  const int GPS_RX = 4, GPS_TX = 5;
  HardwareSerial& gpsSerial = Serial1;
#elif defined(ESP32)                     // ESP32, S2, S3
  const int GPS_RX = 16, GPS_TX = 17;
  HardwareSerial& gpsSerial = Serial1;
#elif defined(ESP8266)
  #include <SoftwareSerial.h>
  const int GPS_RX = 13, GPS_TX = 15;
  SoftwareSerial gpsSerial(GPS_RX, GPS_TX);
#else
  const int GPS_RX = 1, GPS_TX = 0;
  SerialUART& gpsSerial = Serial1;
#endif
unsigned long lastSent = 0;
bool theft = false;

bool goodFix() { return gps.location.isValid() && gps.location.age() < 5000 && gps.satellites.value() >= 4; }
float speedKmh() { return gps.speed.isValid() ? gps.speed.kmph() : 0; }

void sendNow() {
  if (!goodFix()) return;
  bool moving = speedKmh() >= MOVING_KMH;
  if (Zapnode.sendLocation(gps.location.lat(), gps.location.lng(), moving ? speedKmh() : 0,
                           gps.course.isValid() ? gps.course.deg() : 0, gps.satellites.value()))
    lastSent = millis();
}

void setup() {
  Serial.begin(115200);
#if defined(ESP32)
  gpsSerial.begin(GPS_BAUD, SERIAL_8N1, GPS_RX, GPS_TX);
#elif defined(ESP8266)
  gpsSerial.begin(GPS_BAUD);
#else
  gpsSerial.setRX(GPS_RX); gpsSerial.setTX(GPS_TX); gpsSerial.begin(GPS_BAUD);
#endif
  pinMode(THEFT_PIN, OUTPUT); digitalWrite(THEFT_PIN, LOW);
  Zapnode.startOff("THEFT");             // the lock is never switched ON by itself after a power cut
  Zapnode.setWiFi(WIFI_NAME, WIFI_PASS, SETUP_CODE);
  Zapnode.setServer(ZAP_HOST, ZAP_CA);
  Zapnode.onCommand("THEFT", [](bool on) {
    theft = on;
    digitalWrite(THEFT_PIN, on ? HIGH : LOW);   // for a real bike: cut only when the speed is low (see your own rules)
    Zapnode.setState("theft", on);
  });
  Zapnode.onText([](const String& c) -> String {
    if (c == "LOC") {
      if (!goodFix()) return "No GPS fix yet, satellites: " + String(gps.satellites.value());
      sendNow();
      return "https://maps.google.com/?q=" + String(gps.location.lat(), 6) + "," + String(gps.location.lng(), 6);
    }
    return "";
  });
  Zapnode.begin(ZAP_ID, ZAP_KEY);
  Zapnode.setState("theft", false);
  // every 10 s while moving, every 60 s when parked
  Zapnode.every(1000, [] {
    unsigned long gap = speedKmh() >= MOVING_KMH ? 10000UL : 60000UL;
    if (millis() - lastSent >= gap) sendNow();
  });
  Zapnode.every(30000, [] {
    Zapnode.send("sats", (int)gps.satellites.value());
    Zapnode.send("fix", goodFix() ? 1 : 0);
  });
}

void loop() {
  Zapnode.run();
  while (gpsSerial.available()) gps.encode(gpsSerial.read());
}
