// EspOta.h  version 1.1 (ESP32 and ESP8266)
// Code updates from the app, over the same MQTT link the device already uses
// (WiFi or SIM800L/GPRS). No USB, no extra port, no HTTPS needed.
//
// How it works
//   1. In the app: device page > Device settings > Update code, pick the .bin
//      (Arduino IDE: Sketch > Export Compiled Binary).
//   2. The hub sends the command "OTA <size> <md5>".
//   3. This file asks the hub for the code piece by piece (dev/<id>/ota_req) and
//      writes each piece (dev/<id>/ota) into the spare app slot of the flash.
//   4. When all pieces are in and the md5 matches, it reports "ota_ok" and restarts
//      into the new code. If anything goes wrong it reports "ota_fail" and the
//      old code simply keeps running.
//
// ESP32: needs a partition scheme with OTA (two app slots). The defaults have it:
// "Default 4MB with spiffs" or "Minimal SPIFFS (1.9MB APP with OTA)". Not "Huge APP".
// ESP8266 (ESP-01 1MB): the code must be under about 480 KB; pick a Flash Size with
// small or no FS, e.g. "1MB (FS:64KB OTA:~470KB)". Use chunk 2048 and buffer 2200.
//
// Use in a sketch that has `PubSubClient mqtt(...)` and a DEVICE_ID:
//
//   #include "EspOta.h"
//   EspOta ota;
//   setup():       mqtt.setBufferSize(4200);            // >= chunk + 100 (SIM800L: 1200)
//                  ota.begin(mqtt, DEVICE_ID, 4096);    // chunk: 4096 on WiFi, 1024 on SIM800L
//   after every mqtt.connect():  ota.subscribe();
//   in the MQTT callback, first line:
//                  if (ota.handle(topic, payload, len)) return;
//   where a command (text from dev/<id>/cmd) is read, before your own commands:
//                  if (ota.command(cmd)) return;        // takes "OTA ..." commands
//   loop():        ota.loop();
//   optional:      if (ota.busy()) { skip slow work such as GPS prints or SMS checks }
//
// Put this file next to the .ino (same folder). Arduino shows it as a second tab.

#pragma once
#include <Arduino.h>
#include <PubSubClient.h>
#if defined(ESP8266)                 // ESP-01 / NodeMCU: Updater is built in
  #include <Updater.h>
  #define OTA_ERR() Update.getErrorString()
  #define OTA_ABORT() Update.end(false)    // ESP8266 has no abort()
  #define OTA_RESTART() ESP.restart()
#elif defined(ARDUINO_ARCH_RP2040)   // Pico W: new code goes to the LittleFS area first, copied in at restart
  #include <Updater.h>
  #include <LittleFS.h>
  #define OTA_ERR() (String("error ") + Update.getError())
  #define OTA_ABORT() Update.end(false)
  #define OTA_RESTART() rp2040.reboot()
#else
  #include <Update.h>
  #define OTA_ERR() String(Update.errorString())
  #define OTA_ABORT() Update.abort()
  #define OTA_RESTART() ESP.restart()
#endif

class EspOta {
 public:
  void begin(PubSubClient& client, const char* deviceId, uint16_t chunk = 1024) {
    m = &client;
    id = deviceId;
    piece = chunk;
    tOta = "dev/" + id + "/ota";
    tReq = "dev/" + id + "/ota_req";
    tEvent = "dev/" + id + "/event";
  }

  void subscribe() {
    if (m) m->subscribe(tOta.c_str(), 0);
    if (running) { tries = 0; ask(); }   // reconnected in the middle: ask again from where we are
  }

  bool busy() const { return running; }
  uint8_t percent() const { return size ? (uint8_t)((uint64_t)off * 100 / size) : 0; }

  // "OTA <size> <md5>" starts, "OTA CANCEL" stops. Returns true if it was an OTA command.
  bool command(String c) {
    c.trim();
    String up = c; up.toUpperCase();
    if (!up.startsWith("OTA")) return false;
    if (up == "OTA CANCEL") { stop("Cancelled from the app"); return true; }
    int a = c.indexOf(' '), b = c.indexOf(' ', a + 1);
    if (a < 0 || b < 0) { event("ota_fail", "Bad OTA command"); return true; }
    uint32_t n = c.substring(a + 1, b).toInt();
    String sum = c.substring(b + 1); sum.trim(); sum.toLowerCase();
    if (running) OTA_ABORT();
    running = false;
    if (n < 4096 || sum.length() != 32) { event("ota_fail", "Bad OTA command"); return true; }
#if defined(ARDUINO_ARCH_RP2040)
    LittleFS.begin();                      // Pico W keeps the new code in LittleFS (Tools > Flash Size: leave room for it)
#endif
    if (!Update.begin(n, U_FLASH)) { event("ota_fail", String("No room for the new code: ") + OTA_ERR()); return true; }
    Update.setMD5(sum.c_str());
    size = n; off = 0; tries = 0; running = true;
    Serial.printf("OTA: start, %u bytes\n", (unsigned)n);
    event("ota_start", "Getting new code, " + String(n / 1024) + " KB");
    ask();
    return true;
  }

  // MQTT callback: takes the code pieces. Returns true if the message was ours.
  bool handle(const char* topic, const byte* p, unsigned int len) {
    if (tOta != topic) return false;
    if (!running || len < 5) return true;
    uint32_t at = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    if (at != off) return true;            // an old or repeated piece: ignore
    uint32_t n = len - 4;
    if (n > size - off) n = size - off;
    if (Update.write((uint8_t*)p + 4, n) != n) { stop(String("Write failed: ") + OTA_ERR()); return true; }
    off += n; tries = 0;
    if (percent() / 10 != lastTen) { lastTen = percent() / 10; Serial.printf("OTA: %u%%\n", percent()); }
    if (off >= size) finish(); else ask();
    return true;
  }

  void loop() {
    if (!running) return;
    if (millis() - asked > 15000) {        // no answer: ask again, give up after 8 tries
      if (++tries > 8) { stop("No answer from the server"); return; }
      ask();
    }
  }

 private:
  PubSubClient* m = nullptr;
  String id, tOta, tReq, tEvent;
  uint16_t piece = 1024;
  uint32_t size = 0, off = 0, asked = 0;
  uint8_t tries = 0, lastTen = 255;
  bool running = false;

  void ask() {
    asked = millis();
    if (!m || !m->connected()) return;
    char j[48];
    snprintf(j, sizeof j, "{\"off\":%u,\"len\":%u}", (unsigned)off, (unsigned)piece);
    m->publish(tReq.c_str(), j);
  }
  void finish() {
    running = false;
    if (!Update.end(true)) { event("ota_fail", String("Check failed, old code kept: ") + OTA_ERR()); return; }
    event("ota_ok", "New code saved, restarting");
    Serial.println("OTA: done, restarting");
    for (int i = 0; i < 20; i++) { m->loop(); delay(100); }   // let the message go out
    OTA_RESTART();
  }
  void stop(const String& why) {
    if (running) OTA_ABORT();
    running = false;
    Serial.println("OTA: stopped, " + why);
    event("ota_fail", why + ". Old code kept.");
  }
  void event(const char* type, const String& msg) {
    if (!m || !m->connected()) return;
    String j = String("{\"type\":\"") + type + "\",\"msg\":\"" + msg + "\"}";
    m->publish(tEvent.c_str(), j.c_str());
  }
};
