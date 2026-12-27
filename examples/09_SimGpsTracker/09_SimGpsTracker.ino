// 09_SimGpsTracker: GPS tracker over a SIM card on the Zapnode map: live position, route, trips, theft lock.
// Same as 06_GpsTracker, but over a SIM modem, so it works on a bike or car with no WiFi around.
// Not yet run on a board: please tell us how it works for you.
// Board: ESP32 + SIM modem (ready for the LilyGO T-Call SIM800L) + a GPS module that sends NMEA at 9600 baud (NEO-6M etc.).
// Libraries: "TinyGSM" by Volodymyr Shymanskyy, "ESP_SSLClient" by Mobizt, "TinyGPSPlus" by Mikal Hart.
// Wiring (T-Call): GPS TX -> GPIO 18, GPS RX -> GPIO 19, GPS VCC -> 3V3 (or 5V with a regulator), GND -> GND.
//   Theft relay IN -> GPIO 32. Put the GPS antenna where it sees the sky.
// Vehicle power: 12 V -> fuse -> 5 V buck converter (2 A or more) -> board. Never 12 V straight to the board.
// Keep the modem antenna connected whenever the board has power: a SIM modem sends up to 2 W and can damage itself without it.
// App: + Add device > GPS tracker. Commands: LOC (position now), THEFT ON / THEFT OFF.
// Tools > Partition Scheme > "Minimal SPIFFS (1.9MB APP with OTA)" (the sketch is bigger than the default 1.2 MB).
#define TINY_GSM_MODEM_SIM800        // your modem: TINY_GSM_MODEM_SIM7600, TINY_GSM_MODEM_A7672X ...
#define ZAPNODE_SIM
#include <TinyGsmClient.h>
#include <ESP_SSLClient.h>
#include <Zapnode.h>
#include <TinyGPSPlus.h>
#include <Wire.h>
#include "secrets.h"

#if !defined(ESP32) || defined(CONFIG_IDF_TARGET_ESP32C3) || defined(CONFIG_IDF_TARGET_ESP32C6) || defined(CONFIG_IDF_TARGET_ESP32S2)
  #error "This example needs an ESP32 or ESP32-S3 (two free serial ports: modem + GPS)"
#endif

const int MODEM_RX = 26, MODEM_TX = 27, MODEM_PWKEY = 4, MODEM_RST = 5, MODEM_POWER_ON = 23;   // T-Call
const bool TCALL_POWER_CHIP = true;
const int GPS_RX = 18, GPS_TX = 19, GPS_BAUD = 9600;
const int THEFT_PIN = 32;
const float MOVING_KMH = 5;

HardwareSerial& SerialAT = Serial1;
HardwareSerial& gpsSerial = Serial2;
TinyGsm modem(SerialAT);
TinyGsmClient gsm(modem);
TinyGPSPlus gps;
unsigned long lastSent = 0;

bool goodFix() { return gps.location.isValid() && gps.location.age() < 5000 && gps.satellites.value() >= 4; }
float speedKmh() { return gps.speed.isValid() ? gps.speed.kmph() : 0; }
void outPin(int pin, int level) { if (pin >= 0) { pinMode(pin, OUTPUT); digitalWrite(pin, level); } }

void sendNow() {
  if (!goodFix()) return;
  bool moving = speedKmh() >= MOVING_KMH;
  if (Zapnode.sendLocation(gps.location.lat(), gps.location.lng(), moving ? speedKmh() : 0,
                           gps.course.isValid() ? gps.course.deg() : 0, gps.satellites.value()))
    lastSent = millis();
}

void startModem() {
  if (TCALL_POWER_CHIP) { Wire.begin(21, 22); Wire.beginTransmission(0x75); Wire.write(0x00); Wire.write(0x37); Wire.endTransmission(); }
  outPin(MODEM_PWKEY, LOW); outPin(MODEM_RST, HIGH); outPin(MODEM_POWER_ON, HIGH);
  SerialAT.begin(115200, SERIAL_8N1, MODEM_RX, MODEM_TX);
  delay(3000);
  Serial.print("Modem... ");
  if (!modem.restart()) Serial.println("no answer (check wiring and power), trying on");
  else Serial.println(modem.getModemInfo());
  if (strlen(SIM_PIN) && modem.getSimStatus() != 3) modem.simUnlock(SIM_PIN);
}

void setup() {
  Serial.begin(115200);
  gpsSerial.setRxBufferSize(2048);       // GPS data waits here while the board is busy with the SIM (encryption takes seconds)
  gpsSerial.begin(GPS_BAUD, SERIAL_8N1, GPS_RX, GPS_TX);
  pinMode(THEFT_PIN, OUTPUT); digitalWrite(THEFT_PIN, LOW);
  Zapnode.startOff("THEFT");             // the lock is never switched ON by itself after a power cut
  startModem();
  Zapnode.useSim(modem, gsm, SIM_APN, SIM_USER, SIM_PASS);
  Zapnode.setServer(ZAP_HOST, ZAP_CA);
  Zapnode.onCommand("THEFT", [](bool on) {
    digitalWrite(THEFT_PIN, on ? HIGH : LOW);   // for a real vehicle: cut only when the speed is low (your own rules)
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
  Zapnode.every(1000, [] {                // every 10 s while moving, every 60 s when parked
    unsigned long gap = speedKmh() >= MOVING_KMH ? 10000UL : 60000UL;
    if (millis() - lastSent >= gap) sendNow();
  });
  Zapnode.every(300000, [] {             // every 5 min: each changed value sends the state again (SIM data)
    Zapnode.send("sats", (int)gps.satellites.value());
    Zapnode.send("fix", goodFix() ? 1 : 0);
  });
}

void loop() {
  Zapnode.run();
  while (gpsSerial.available()) gps.encode(gpsSerial.read());
}
