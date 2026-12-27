// Zapnode.h: connect an IoT board to the Zapnode app in a few lines.
// Boards: ESP32 / ESP32-S2 / S3 / C3 / C6, ESP8266 (NodeMCU, D1 mini, ESP-01), Raspberry Pi Pico W.
// Internet: WiFi (all boards), a SIM modem (Zapnode.useSim, TinyGSM), Ethernet on ESP32 (Zapnode.useEthernet).
//
//   #include <Zapnode.h>
//   #include "secrets.h"          // ZAP_ID, ZAP_KEY, ZAP_HOST, ZAP_CA, WIFI_NAME, WIFI_PASS, SETUP_CODE
//
//   void setup() {
//     Serial.begin(115200);
//     pinMode(26, OUTPUT);
//     Zapnode.setWiFi(WIFI_NAME, WIFI_PASS, SETUP_CODE);
//     Zapnode.setServer(ZAP_HOST, ZAP_CA);
//     Zapnode.onCommand("FAN", [](bool on) { digitalWrite(26, on); });     // app sends FAN ON / FAN OFF
//     Zapnode.onValue("SPEED", [](int v) { analogWrite(25, v); });        // app sends SPEED 128
//     Zapnode.begin(ZAP_ID, ZAP_KEY);
//   }
//   void loop() {
//     Zapnode.run();                                                      // never use long delay()
//     Zapnode.every(5000, [] { Zapnode.send("temp", 24.5); });            // a reading for graphs
//   }
//
// Built in (no code needed), same as the starter sketch 1.6:
//   encrypted connection (TLS 8883) with your server's certificate, rolling login code,
//   code update from the app (OTA), 2 saved WiFi + setup hotspot "ESP-Setup-<ID>" (5x power ON/OFF),
//   PIN n ON/OFF/PWM/READ, WATCH and AUTO rules on the board, RESTART, WIFI commands,
//   state every 30 s, offline reason for the app (power cut / router off / internet down),
//   timers from the app that run on the board (keep running with no internet, see ZapnodeSched.h),
//   local control with no internet: local page http://<board IP>/ on the same WiFi (login = setup code),
//   and Bluetooth on ESP32 boards when you write #define ZAPNODE_BLE before #include <Zapnode.h>.
// Include it in ONE file of your sketch only (the main .ino).
//
// VERSION HISTORY
//   0.1  first version, made from starter_wifi 1.6 (2 Dec 2026)
//   0.2  every(): two timers with the same period now both run; LED ON/OFF right way on ESP8266
//        (built-in LED is active LOW there); new example 00_BoardTest (9 Dec 2026)
//   0.3  local control with no internet (11 Dec 2026): local page + local API on the same WiFi
//        (http://<board IP>/ or http://<ID>.local/, login with the setup code), board IP in the state
//        for the app, changes made offline are told to the app later; Bluetooth (BLE) control on
//        ESP32 boards with #define ZAPNODE_BLE (needs the NimBLE-Arduino library);
//        server reconnect waits longer while the internet is down, so the local page stays fast
//   1.0  all boards (17 Dec 2026): board families in ZapnodePlatform.h, new: Raspberry Pi Pico W;
//        own pin list for ESP32-S2/S3/C3/C6 (0.3 used the classic ESP32 list on all of them);
//        MQTT keepalive 60 s (no reconnects on slow links); state has "chip" + "board";
//        clock not set: asks the time servers again every 30 s and logs in again with the
//        rolling code once the clock is set
//   1.0.1 (19 Dec 2026): server name mqtt.zapnode.app (own domain), no other change.
//   1.0.2 (19 Dec 2026): Zapnode.activeLow(pin) for relay modules that switch ON with LOW:
//        "PIN n ON" drives LOW, state p<n> = 1 means ON, pin starts OFF. HIGH/LOW words set the exact level.
//   1.1.0 (23 Dec 2026): timers on the board: the app's switch timers (up to 8) are kept in flash and run
//        from the board's own clock, also with no internet (SCHEDJSON from the server, SCHED to list them,
//        state "schedVer" + "clock"); Zapnode.setTime() / utcTime() for a clock module (RTC);
//        state p<n> follows the real pin (also when your own code switched it); activeLow pins are in the
//        state from the start; state "cmds" = your onCommand / onValue names for the app's command list;
//        send(): text longer than 200 characters is cut, NaN/inf is sent as null, value names are checked
//        (1-24 letters, numbers, _ . -) with a warning on Serial; Serial commands up to 1000 characters
//   1.1.1 (23 Dec 2026): a timer that reaches the board late (board was off or offline at its start) switches ON
//        at once when it is inside its ON time; the same timers sent again change nothing; Serial tells
//        after a restart whether a timer was switched ON again
//   1.1.2 (23 Dec 2026): after a power cut each switch comes back as it was (last ON/OFF kept in flash),
//        then the timers that started or stopped while the board was off are applied; Zapnode.startOff()
//        for switches that must stay OFF after a power cut (heater, pump, motor); changes made with no server
//        are sent later with their time and source; Zapnode.sendLocation() for GPS trackers (example 06_GpsTracker)
//   1.2.0 (25 Dec 2026): SIM modems (Zapnode.useSim with TinyGSM: SIM800L, SIM7600, A7670 ...), encrypted on the
//        board itself so 2G modems use port 8883 too, clock from the mobile network, state every 5 min on SIM;
//        Ethernet on ESP32 (Zapnode.useEthernet: WT32-ETH01, LAN8720, W5500); state "link" = SIM / Ethernet;
//        link down: tries every 10 s for the first 2 min, then every 30 s;
//        examples 07_SimRelay, 08_Ethernet, 09_SimGpsTracker
#pragma once
#include <Arduino.h>
#include <functional>
#include "ZapnodePlatform.h"                    // board families: ESP32 (all), ESP8266, Pico W
#include <PubSubClient.h>
#if defined(ZAPNODE_BLE) && defined(ESP32)
  #include "sdkconfig.h"
  #if defined(CONFIG_BT_ENABLED)
    #include <NimBLEDevice.h>                   // Bluetooth control: library "NimBLE-Arduino" 2.x
    #define ZAPNODE_HAS_BLE 1
  #else
    #warning "Zapnode: this board has no Bluetooth LE (ESP32-S2?), ZAPNODE_BLE is ignored"
  #endif
#elif defined(ZAPNODE_BLE)
  #warning "Zapnode: Bluetooth control is for ESP32 boards only in this version, ZAPNODE_BLE is ignored"
#endif
#if defined(ZAPNODE_SIM)                       // 1.2.0: SIM modem instead of WiFi (put #define TINY_GSM_MODEM_... first)
  #ifndef TINY_GSM_RX_BUFFER
    #define TINY_GSM_RX_BUFFER 1024             // bigger receive buffer: encrypted data comes in large blocks
  #endif
  #include <TinyGsmClient.h>                    // library "TinyGSM" by Volodymyr Shymanskyy
  #include <ESP_SSLClient.h>                    // library "ESP_SSLClient" by Mobizt: encryption on the board itself
#endif
#include "EspOta.h"
#include "EspOtp.h"
#include <time.h>
#include <sys/time.h>
#include <DNSServer.h>

#define ZAPNODE_LIB_VERSION "1.2.0"

namespace zapnode_impl {

struct WifiCfg { uint32_t magic; char ssid[2][33]; char pass[2][65]; };
struct BootCnt { uint32_t magic; uint8_t n; };
struct Rule { int8_t in, inLv, out, outLv; uint16_t sec; bool running; unsigned long until; };

// settings, filled by Zapnode.setWiFi / setServer / begin
const char* WIFI_NAME = "";
const char* WIFI_PASS = "";
const char* SETUP_CODE = "";
const char* MQTT_HOST = "mqtt.zapnode.app";
const char* MQTT_ID = "";
const char* MQTT_PASS = "";
const char* CA_CERT = "";
bool useTls = false;
const char* fwName = "zapnode-" ZAPNODE_LIB_VERSION;

// your own commands and values (Zapnode.onCommand / onValue / onText / send / setState)
struct UserCmd { String name; std::function<void(bool)> onOff; std::function<void(int)> onNum; };
UserCmd userCmds[16]; int nUserCmds = 0;
std::function<String(const String&)> userText;
struct UserVal { String key, json; };
UserVal userVals[16]; int nUserVals = 0;
extern bool stateDue;
bool keyOk(const String& key) {             // the server keeps only names of 1-24 letters, numbers, _ . -
  bool ok = key.length() >= 1 && key.length() <= 24;
  for (unsigned i = 0; ok && i < key.length(); i++) { char c = key[i]; ok = isAlphaNumeric(c) || c == '_' || c == '.' || c == '-'; }
  static String warned;
  if (!ok && warned.indexOf("|" + key + "|") < 0 && warned.length() < 300) {
    warned += "|" + key + "|";
    Serial.println("Zapnode: value name \"" + key + "\" is not sent: use 1-24 letters, numbers, _ . - (no spaces)");
  }
  return ok;
}
void userSet(const String& key, const String& json) {
  if (!keyOk(key)) return;
  for (int i = 0; i < nUserVals; i++) if (userVals[i].key == key) { if (userVals[i].json != json) { userVals[i].json = json; stateDue = true; } return; }
  if (nUserVals < 16) { userVals[nUserVals++] = { key, json }; stateDue = true; }
}
String userState() { String s; for (int i = 0; i < nUserVals; i++) s += ",\"" + userVals[i].key + "\":" + userVals[i].json; return s; }

// ---- forward declarations ----
bool userCommand(const String& c);
bool pinOk(int p);
bool pinInOk(int p);
bool inputOnly(int p);
String loadCfg();
void saveCfg();
void setOut(int p, int lv);
bool canPullDown(int p);
void startWatch(int p, int mode);
void loadRules();
String ruleText(int i);
int level(const String& w);
String watchCommand(String c);
String autoCommand(String c);
void checkPins();
void sendState();
void reply(const String& s);
String pinCommand(String c);
String apName();
bool hasWifi(int i);
void saveWifi();
void loadWifi();
void rememberWifi(const String& ss, const String& pw);
void wifiConnect(int i);
BootCnt bootGet();
void bootPut(uint8_t n);
void bootReason();
bool powerCycleCheck();
void bootCountLoop();
void scanNow();
void startSetup(const String& why);
void stopSetup();
void startTry();
void tryLoop();
void setupLoop();
void wifiLoop();
String wifiText();
String wifiCommand(String rest);
void setupWeb();
void startWiFi();
void onCommand(String c);
void onMqtt(char* topic, byte* p, unsigned int len);
void connectMqtt();
void zapSetup();
void zapLoop();
void localPage();
void localSetup();
void localLoop();
String localText();
String schedState();
String schedCommand(const String& json);
String schedList();
String schedClear();
void schedLoad();
void schedLoop();
void rememberSwitch(const String& key, bool on);
String clockHM();

const unsigned long AUTO_WARMUP_MS = 60000;   // rules wait this long after power ON (PIR warm-up)
#if defined(ZAP_BEARSSL)
BearSSL::WiFiClientSecure net;
BearSSL::X509List* caList = nullptr;
#else
WiFiClientSecure net;
#endif
WiFiClient plainNet;
PubSubClient mqtt;
EspOta ota;
String tState, tCmd, tReply, tLoc;
bool led = false;
unsigned long lastState = 0;
unsigned long restartAt = 0;         // set by RESTART: restart a moment later, after the reply went out
int16_t pinVal[ZAP_PINS];                 // -1 = not used from the app, else 0/1 or PWM 0-255
bool lowOn[ZAP_PINS];                     // 1.0.2: Zapnode.activeLow(pin): ON = LOW on this pin (most relay modules)
bool pinOut[ZAP_PINS];                    // 1.1.0: an ON/OFF output: p<n> follows the real pin (also when your code switched it)

bool pinOk(int p) {
  if (p < 0 || p >= ZAP_PINS) return false;
  for (int b : BLOCKED) if (b == p) return false;
  return true;
}
bool pinInOk(int p) {
  if (p < 0 || p >= ZAP_PINS) return false;
  for (int b : BLOCKED_IN) if (b == p) return false;
  return true;
}
bool inputOnly(int p) { return zapInputOnly(p); }

// ---------- WATCH + AUTO (saved on the board) ----------
int8_t   watchMode[ZAP_PINS];             // 0 = not watched, 1 = plain input, 2 = pull-up, 3 = pull-down
uint8_t  watchLast[ZAP_PINS];
unsigned long watchSince[ZAP_PINS];       // debounce: when a different reading was first seen
const int MAX_RULES = 4;
Rule rules[MAX_RULES];
int nRules = 0;
bool stateDue = false;
#if !defined(ZAP_EEPROM)
Preferences prefs;
#endif

String loadCfg() {
#if defined(ZAP_EEPROM)
  String s;
  for (int i = 0; i < 255; i++) { uint8_t b = EEPROM.read(i); if (b == 0 || b == 255) break; s += (char)b; }
  return s;
#else
  prefs.begin("starter", true); String s = prefs.getString("cfg", ""); prefs.end(); return s;
#endif
}
void saveCfg() {
  String s;                                       // "W32:1;W25:2;A32:1:26:0:30;"
  for (int p = 0; p < ZAP_PINS; p++) if (watchMode[p]) s += "W" + String(p) + ":" + String(watchMode[p]) + ";";
  for (int i = 0; i < nRules; i++) { Rule& r = rules[i];
    s += "A" + String(r.in) + ":" + String(r.inLv) + ":" + String(r.out) + ":" + String(r.outLv) + ":" + String(r.sec) + ";"; }
#if defined(ZAP_EEPROM)
  for (unsigned i = 0; i < 255; i++) EEPROM.write(i, i < s.length() ? s[i] : 0);
  EEPROM.commit();
#else
  prefs.begin("starter", false); prefs.putString("cfg", s); prefs.end();
#endif
}

void setOut(int p, int lv) { pinMode(p, OUTPUT); digitalWrite(p, lv ? HIGH : LOW); pinVal[p] = (lv ? 1 : 0) ^ (lowOn[p] ? 1 : 0); pinOut[p] = true; }   // pinVal: 1 = ON
// p<n> shows the real pin: your own code (onCommand "R1" -> digitalWrite 26) may switch a pin the app also uses
void refreshPins() {
  static unsigned long last = 0;
  if (millis() - last < 200) return;
  last = millis();
  for (int p = 0; p < ZAP_PINS; p++) {
    if (!pinOut[p] || watchMode[p] || pinVal[p] < 0 || pinVal[p] > 1) continue;
    int16_t v = (digitalRead(p) ? 1 : 0) ^ (lowOn[p] ? 1 : 0);
    if (v != pinVal[p]) { pinVal[p] = v; stateDue = true; }
  }
}

bool canPullDown(int p) { return zapCanPullDown(p); }

void startWatch(int p, int mode) {
  watchMode[p] = mode;
  zapPinWatch(p, mode);
  delay(2);
  watchLast[p] = digitalRead(p); watchSince[p] = 0; pinVal[p] = watchLast[p];
}

void loadRules() {
  String s = loadCfg();
  int at = 0;
  while (at < (int)s.length()) {
    int end = s.indexOf(';', at); if (end < 0) break;
    String part = s.substring(at + 1, end); char kind = s[at]; at = end + 1;
    int v[5] = {0, 0, 0, 0, 0}, n = 0, from = 0;
    while (n < 5) { int c = part.indexOf(':', from); v[n++] = part.substring(from, c < 0 ? part.length() : c).toInt(); if (c < 0) break; from = c + 1; }
    if (kind == 'W' && n >= 2 && pinInOk(v[0])) startWatch(v[0], v[1]);
    if (kind == 'A' && n == 5 && nRules < MAX_RULES && pinInOk(v[0]) && pinOk(v[2]))
      rules[nRules++] = { (int8_t)v[0], (int8_t)v[1], (int8_t)v[2], (int8_t)v[3], (uint16_t)v[4], false, 0 };
  }
  for (int i = 0; i < nRules; i++) {                // outputs start in their resting state (relay OFF)
    if (!watchMode[rules[i].in]) startWatch(rules[i].in, 1);
    setOut(rules[i].out, !rules[i].outLv);
  }
}

String ruleText(int i) {
  Rule& r = rules[i];
  String t = String(i + 1) + ": GPIO " + String((int)r.in) + (r.inLv ? " HIGH" : " LOW");
  t += " -> GPIO " + String((int)r.out) + (r.outLv ? " HIGH" : " LOW");
  t += r.sec ? " for " + String(r.sec) + " s" : String(" (stays)");
  return t;
}

int level(const String& w) { return w == "HIGH" || w == "ON" || w == "1" ? 1 : w == "LOW" || w == "OFF" || w == "0" ? 0 : -1; }

// "WATCH 32" / "WATCH 32 PULLUP" / "WATCH 32 PULLDOWN" / "WATCH 32 OFF"
String watchCommand(String c) {
  c = c.substring(6); c.trim();
  int sp = c.indexOf(' ');
  int p = (sp < 0 ? c : c.substring(0, sp)).toInt();
  String what = sp < 0 ? "" : c.substring(sp + 1); what.trim();
  if (!pinInOk(p)) return "GPIO " + String(p) + " can't be watched";
  if (what == "OFF") {
    for (int i = 0; i < nRules; i++) if (rules[i].in == p) return "GPIO " + String(p) + " is used by AUTO " + String(i + 1) + ", delete that first";
    watchMode[p] = 0; saveCfg(); return "GPIO " + String(p) + " not watched any more";
  }
  if (what == "PULLDOWN" && !canPullDown(p)) return "GPIO " + String(p) + " has no inside pull-down: put a 10k resistor from it to GND and use WATCH " + String(p);
  int mode = what == "PULLUP" ? 2 : what == "PULLDOWN" ? 3 : 1;
  startWatch(p, mode); saveCfg();
  return "Watching GPIO " + String(p) + (mode == 2 ? " (pull-up)" : mode == 3 ? " (pull-down)" : "") + ", now " + (watchLast[p] ? "HIGH" : "LOW");
}

// "AUTO 32 HIGH 26 LOW 30" / "AUTO LIST" / "AUTO DEL 1" / "AUTO CLEAR"
String autoCommand(String c) {
  c = c.substring(5); c.trim();
  if (c == "LIST" || c == "") { String s = nRules ? "" : "No AUTO rules"; for (int i = 0; i < nRules; i++) { if (i) s += "\n"; s += ruleText(i); } return s; }
  if (c == "CLEAR") { nRules = 0; saveCfg(); return "All AUTO rules deleted"; }
  if (c.startsWith("DEL ")) {
    int k = c.substring(4).toInt() - 1;
    if (k < 0 || k >= nRules) return "No rule " + String(k + 1);
    for (int i = k; i < nRules - 1; i++) rules[i] = rules[i + 1];
    nRules--; saveCfg(); return "Rule " + String(k + 1) + " deleted";
  }
  String w[5]; int n = 0, from = 0;
  while (n < 5) { int sp = c.indexOf(' ', from); w[n++] = c.substring(from, sp < 0 ? c.length() : sp); if (sp < 0) break; from = sp + 1; while (from < (int)c.length() && c[from] == ' ') from++; }
  const String use = "Use: AUTO 32 HIGH 26 LOW 30 (when GPIO 32 is HIGH, GPIO 26 LOW for 30 s)";
  if (n < 5) return use;
  int in = w[0].toInt(), inLv = level(w[1]), out = w[2].toInt(), outLv = level(w[3]), sec = w[4].toInt();
  if (inLv < 0 || outLv < 0 || sec < 0 || sec > 65000) return use;
  if (!pinInOk(in)) return "GPIO " + String(in) + " can't be watched";
  if (!pinOk(out) || out == in) return "GPIO " + String(out) + " can't be switched";
  for (int i = 0; i < nRules; i++) {               // the same rule again: change it, don't add a second one
    Rule& r = rules[i];
    if (r.in != in || r.inLv != inLv || r.out != out) continue;
    r.outLv = outLv; r.sec = sec; r.running = false; setOut(out, !outLv); saveCfg();
    return "AUTO " + ruleText(i) + " (updated, no new rule)";
  }
  if (nRules >= MAX_RULES) return "Already 4 rules: AUTO DEL n first";
  rules[nRules++] = { (int8_t)in, (int8_t)inLv, (int8_t)out, (int8_t)outLv, (uint16_t)sec, false, 0 };
  if (!watchMode[in]) startWatch(in, inLv ? (canPullDown(in) ? 3 : 1) : (inputOnly(in) ? 1 : 2));   // loose wire = resting level
  setOut(out, !outLv);
  saveCfg();
  return "AUTO " + ruleText(nRules - 1);
}

void checkPins() {
  static unsigned long last = 0;
  if (millis() - last < 10) return;
  last = millis();
  for (int p = 0; p < ZAP_PINS; p++) {
    if (!watchMode[p]) continue;
    uint8_t v = digitalRead(p);
    if (v == watchLast[p]) { watchSince[p] = 0; continue; }
    if (!watchSince[p]) { watchSince[p] = millis() | 1; continue; }
    if (millis() - watchSince[p] < 50) continue;   // must stay changed for 50 ms (no bouncing)
    watchLast[p] = v; watchSince[p] = 0; pinVal[p] = v; stateDue = true;
    Serial.printf("GPIO %d %s\n", p, v ? "HIGH" : "LOW");
    if (millis() < AUTO_WARMUP_MS) { bool used = false; for (int i = 0; i < nRules; i++) used |= rules[i].in == p;
      if (used) Serial.printf("  (AUTO waits %lu s more: sensor warm-up)\n", (AUTO_WARMUP_MS - millis()) / 1000); continue; }
    for (int i = 0; i < nRules; i++) {
      Rule& r = rules[i];
      if (r.in != p || r.inLv != v) continue;
      setOut(r.out, r.outLv);
      r.running = r.sec > 0; r.until = millis() + (unsigned long)r.sec * 1000UL;
      Serial.printf("  AUTO %d: GPIO %d %s%s\n", i + 1, r.out, r.outLv ? "HIGH" : "LOW", r.sec ? (" for " + String(r.sec) + " s").c_str() : "");
    }
  }
  for (int i = 0; i < nRules; i++) {
    Rule& r = rules[i];
    if (r.running && watchLast[r.in] == r.inLv) r.until = millis() + (unsigned long)r.sec * 1000UL;   // still moving: count from the last motion
    if (r.running && (long)(millis() - r.until) >= 0) { r.running = false; setOut(r.out, !r.outLv); stateDue = true;
      Serial.printf("  AUTO %d done: GPIO %d %s\n", i + 1, r.out, r.outLv ? "LOW" : "HIGH"); }
  }
}

// ---- offline reason (1.6) ----
const char* bootWhy = "other";   // why this start: power | crash | ota | soft | other
bool wifiLost = false;           // WiFi itself dropped since the last server connection
bool netSent = false;            // the first state after a server connection carries the WiFi note
bool everOnline = false;         // reached the server at least once since this start

bool localOn = true;              // local page / local API / Bluetooth allowed (Zapnode.setLocal)

// 1.2.0: the link to the internet. WiFi by default; Zapnode.useSim() / Zapnode.useEthernet() change it.
enum { LINK_WIFI = 0, LINK_SIM = 1, LINK_ETH = 2 };
uint8_t linkType = LINK_WIFI;
Client* linkClient = nullptr;                    // SIM: the encrypted (or plain) client over the modem
std::function<bool()> linkUp;                    // link ready (SIM: data on; Ethernet: cable in + IP address)
std::function<void()> linkKeep;                  // bring the link back (called while it is down, every 10 s for 2 min, then every 30 s)
std::function<int()> linkRssi;                   // signal in dBm, 0 = not known
std::function<String()> linkIp;
std::function<uint32_t()> linkTime;              // SIM: UTC time from the network (no internet time servers over SIM)
std::function<void(uint32_t)> linkCertTime;      // SIM: certificate dates are checked with this time
std::function<void()> linkPrepare;               // SIM: set up the client once the CA is known
uint32_t civilToUtc(int y, int mo, int d, int h, int mi, int se) {   // date + time (UTC) -> seconds since 1970
  y -= mo <= 2; int era = (y >= 0 ? y : y - 399) / 400; unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  long days = (long)era * 146097 + (long)doe - 719468;
  return (uint32_t)((int64_t)days * 86400 + h * 3600L + mi * 60L + se);   // 64-bit: fine after 2038
}
const char* linkName() { return linkType == LINK_SIM ? "SIM" : linkType == LINK_ETH ? "Ethernet" : "WiFi"; }
unsigned long linkCheckAt = 0; bool linkWasUp = false;
bool netUp() {
  if (linkType == LINK_WIFI) return WiFi.status() == WL_CONNECTED;
  if (linkType == LINK_SIM) {                    // asking the modem costs time: at most every 10 s, never while connected
    if (mqtt.connected()) return linkWasUp = true;
    if (linkCheckAt && millis() - linkCheckAt < 10000) return linkWasUp;
    linkCheckAt = millis();
  }
  return linkWasUp = (linkUp && linkUp());
}
String netIp() { if (!netUp()) return ""; return linkType == LINK_WIFI ? WiFi.localIP().toString() : (linkIp ? linkIp() : String("")); }
int netRssi() { return linkType == LINK_WIFI ? (int)WiFi.RSSI() : (linkRssi ? linkRssi() : 0); }
bool hasLocalPage() { return linkType != LINK_SIM; }   // a SIM has no address that phones nearby can open
void linkClock() {                               // SIM: set the board clock from the mobile network
  if (!linkTime || time(nullptr) > 1700000000) return;
  uint32_t t = linkTime();
  if (t > 1700000000) { struct timeval tv = { (time_t)t, 0 }; settimeofday(&tv, nullptr); Serial.println("Clock set from the mobile network"); }
}
void linkLoop() {                                // non-WiFi link is down: try every 10 s for the first 2 min, then every 30 s
  static unsigned long last = 0, seen = 0, downSince = 0; static bool first = true;
  unsigned long now = millis();
  if (first || now - seen > 1000) downSince = now;  // not called for 1 s = the link was up: a new outage starts
  seen = now;
  if (!first && now - last < (now - downSince < 120000UL ? 10000UL : 30000UL)) return;
  first = false; last = now;
  if (everOnline) wifiLost = true;
  Serial.printf("%s link down, connecting...\n", linkName());
  if (linkKeep) linkKeep();
  linkCheckAt = 0;                               // ask the modem again now
  if (netUp()) { Serial.printf("%s link up, IP %s\n", linkName(), netIp().c_str()); linkClock(); }
}
String stateJson(bool online) {
  String ip = hasLocalPage() ? netIp() : "";
  String j = String("{\"online\":") + (online ? "true" : "false") + ",\"fw\":\"" + fwName + "\",\"led\":" + (led ? "true" : "false") +
             ",\"rssi\":" + netRssi() + ",\"chip\":\"" + zapChipId() + "\",\"board\":\"" + ZAP_FAMILY + "\"" +
             ",\"net\":{\"boot\":\"" + bootWhy + "\",\"up\":" + String(millis() / 1000) + ",\"wifiLost\":" + (wifiLost ? "true" : "false") +
             (linkType != LINK_WIFI ? ",\"link\":\"" + String(linkName()) + "\"" : String("")) +
             (localOn && ip.length() ? ",\"ip\":\"" + ip + "\",\"local\":\"" + String(MQTT_ID) + ".local\"" : String("")) + "}";
  for (int p = 0; p < ZAP_PINS; p++) if (pinVal[p] >= 0) j += ",\"p" + String(p) + "\":" + String(pinVal[p]);
  j += userState();
  j += schedState();                              // 1.1.0: timers on the board: version + clock
  if (nUserCmds) {                                // 1.1.0: your commands, for the app's command list
    j += ",\"cmds\":[";
    int n = 0;
    for (int i = 0; i < nUserCmds && n < 60; i++) { String c = userCmds[i].name; c.toUpperCase();
      if (userCmds[i].onOff) { j += String(n ? "," : "") + "\"" + c + " ON\",\"" + c + " OFF\""; n += 2; }
      if (userCmds[i].onNum) { j += String(n ? "," : "") + "\"" + c + " <n>\""; n++; } }
    j += "]";
  }
  j += "}";
  return j;
}

void sendState() {
  if (!mqtt.connected()) { stateDue = true; return; }   // sent as soon as the server is back
  String j = stateJson(true);
  mqtt.publish(tState.c_str(), j.c_str(), true);
  lastState = millis();
  if (!netSent) { netSent = true; wifiLost = false; }   // the app has the note now
}

String* replyCapture = nullptr;     // local page / Bluetooth: the reply goes back to the phone too
String cmdFrom = "";                 // "" = app or Serial, else "local page" / "Bluetooth"
String offlineNote;                  // local changes while the server was not reachable, told to the app later
bool offlineCut = false;             // the oldest of them were left out (too many)
void reply(const String& s) {
  Serial.println("> " + s);
  if (replyCapture) { if (replyCapture->length()) *replyCapture += "\n"; *replyCapture += s; }
  if (mqtt.connected()) mqtt.publish(tReply.c_str(), (cmdFrom.length() ? s + " (" + cmdFrom + ")" : s).c_str());
  else if (cmdFrom.length()) {                     // 1.1.2: with time and source; the newest are kept
    String item = clockHM() + s + " (" + cmdFrom + ")";
    offlineNote += (offlineNote.length() ? "; " : "") + item;
    while (offlineNote.length() > 900) { int c = offlineNote.indexOf("; "); offlineNote = c < 0 ? String("") : offlineNote.substring(c + 2); offlineCut = true; }
  }
}

#include "ZapnodeSched.h"                         // 1.1.0: timers from the app that run on the board

// "PIN 5 ON" / "PIN 5 OFF" / "PIN 5 PWM 128" / "PIN 5 READ"
String pinCommand(String c) {
  c = c.substring(4); c.trim();
  int sp = c.indexOf(' ');
  if (sp < 1) return "Use: PIN 5 ON, PIN 5 OFF, PIN 5 PWM 128, PIN 5 READ";
  int p = c.substring(0, sp).toInt();
  String what = c.substring(sp + 1); what.trim();
  if (what == "READ" && pinInOk(p)) {
    if (!watchMode[p]) { pinMode(p, inputOnly(p) ? INPUT : INPUT_PULLUP); delay(2); }
    int v = digitalRead(p); pinVal[p] = v; pinOut[p] = false; return "GPIO " + String(p) + " is " + (v ? "HIGH" : "LOW");
  }
  if (!pinOk(p)) return "GPIO " + String(p) + " can't be used from the app";
  if (watchMode[p]) return "GPIO " + String(p) + " is an input (WATCH/AUTO), not switched. Send WATCH " + String(p) + " OFF first";
  for (int i = 0; i < nRules; i++) if (rules[i].out == p) rules[i].running = false;   // you switched it yourself: the rule's timer stops
  // ON/OFF (and 1/0) switch the device: on an activeLow() pin ON drives LOW. HIGH/LOW always set that exact level.
  if (what == "ON" || what == "1")  { setOut(p, lowOn[p] ? 0 : 1); rememberSwitch("P" + String(p), true); return "GPIO " + String(p) + " ON"; }
  if (what == "OFF" || what == "0") { setOut(p, lowOn[p] ? 1 : 0); rememberSwitch("P" + String(p), false); return "GPIO " + String(p) + " OFF"; }
  if (what == "HIGH" || what == "LOW") rememberSwitch("P" + String(p), (what == "HIGH") != lowOn[p]);
  if (what == "HIGH") { setOut(p, 1); return "GPIO " + String(p) + " HIGH" + (lowOn[p] ? " (OFF)" : " (ON)"); }
  if (what == "LOW")  { setOut(p, 0); return "GPIO " + String(p) + " LOW" + (lowOn[p] ? " (ON)" : " (OFF)"); }
  if (what.startsWith("PWM")) {
    int v = constrain(what.substring(3).toInt(), 0, 255);
    pinMode(p, OUTPUT); analogWrite(p, v); pinVal[p] = v; pinOut[p] = false;
    return "GPIO " + String(p) + " PWM " + String(v);
  }
  return "Use: PIN 5 ON, PIN 5 OFF, PIN 5 PWM 128, PIN 5 READ";
}

// ---------- WiFi: 2 saved networks, setup hotspot, 5x power ON/OFF ----------
const int POWER_CYCLES = 5;                       // quick power ON/OFF to open setup
const unsigned long BOOT_COUNT_MS = 8000;         // ON longer than this = normal start, counter back to 0
const unsigned long TRY_MS = 25000;               // time to test a new WiFi
const unsigned long SETUP_IDLE_MS = 600000;       // setup hotspot closes after 10 min with nobody using it
const uint32_t WIFI_MAGIC = 0x57494631, BOOT_MAGIC = 0x424F4F54;
#if defined(ZAP_EEPROM)
const int EE_BOOT = 256, EE_WIFI = 272, EE_FW = 480;   // 0-255 = WATCH/AUTO settings, WiFi uses 272-471, 480 = last version
ZapWebServer server(80);
#else
ZapWebServer server(80);
Preferences wprefs;
#endif
DNSServer dns;
WifiCfg wcfg;
bool setupMode = false;                   // setup hotspot is open
int wifiSlot = 0;                         // network in use now
unsigned long wifiDownSince = 0;
String pendingWifiNote;                   // told to the app once it is back
bool bootCountOpen = false;
bool trying = false;                      // testing a new WiFi
String trySsid, tryPass, tryResult = "idle";
unsigned long tryStart = 0, tryAt = 0, setupAt = 0, setupLastUse = 0, setupDoneAt = 0;
String scanText;                          // "rssi<TAB>name" lines for the setup page

String apName() { return String("ESP-Setup-") + MQTT_ID; }
bool hasWifi(int i) { return wcfg.ssid[i][0] != 0; }

void saveWifi() {
#if defined(ZAP_EEPROM)
  EEPROM.put(EE_WIFI, wcfg); EEPROM.commit();
#else
  wprefs.putBytes("w", &wcfg, sizeof wcfg);
#endif
}

void loadWifi() {
#if defined(ZAP_EEPROM)
  EEPROM.get(EE_WIFI, wcfg);
#else
  wprefs.begin("starterwifi", false);
  if (wprefs.getBytes("w", &wcfg, sizeof wcfg) != sizeof wcfg) wcfg.magic = 0;
#endif
  if (wcfg.magic != WIFI_MAGIC) {                 // first start: keep the WiFi from the code
    memset(&wcfg, 0, sizeof wcfg);
    wcfg.magic = WIFI_MAGIC;
    if (strlen(WIFI_NAME) && strcmp(WIFI_NAME, "YOUR-WIFI") != 0) { strncpy(wcfg.ssid[0], WIFI_NAME, 32); strncpy(wcfg.pass[0], WIFI_PASS, 64); }
    saveWifi();
  }
  for (int i = 0; i < 2; i++) { wcfg.ssid[i][32] = 0; wcfg.pass[i][64] = 0; }
}

// a new WiFi worked: it becomes the main one, the old main one becomes the backup
void rememberWifi(const String& ss, const String& pw) {
  if (ss != wcfg.ssid[0]) { memcpy(wcfg.ssid[1], wcfg.ssid[0], 33); memcpy(wcfg.pass[1], wcfg.pass[0], 65); }
  memset(wcfg.ssid[0], 0, 33); memset(wcfg.pass[0], 0, 65);
  strncpy(wcfg.ssid[0], ss.c_str(), 32); strncpy(wcfg.pass[0], pw.c_str(), 64);
  saveWifi();
  wifiSlot = 0;
}

void wifiConnect(int i) {
  wifiSlot = i;
  wifiDownSince = millis();
  Serial.printf("WiFi: trying %s (%s)\n", wcfg.ssid[i], i ? "backup" : "main");
  WiFi.begin(wcfg.ssid[i], wcfg.pass[i]);
}

BootCnt bootGet() {
  BootCnt b = { BOOT_MAGIC, 0 };
#if defined(ZAP_EEPROM)
  EEPROM.get(EE_BOOT, b);
  if (b.magic != BOOT_MAGIC) b = { BOOT_MAGIC, 0 };
#else
  b.n = wprefs.getUChar("boots", 0);
#endif
  return b;
}
void bootPut(uint8_t n) {
#if defined(ZAP_EEPROM)
  BootCnt b = { BOOT_MAGIC, n }; EEPROM.put(EE_BOOT, b); EEPROM.commit();
#else
  wprefs.putUChar("boots", n);
#endif
}

void bootReason() {
  char last[24] = "";
  bool powerOn;
  bootWhy = zapResetKind(powerOn);
#if defined(ZAP_EEPROM)
  EEPROM.get(EE_FW, last); last[23] = 0;
  if (strcmp(last, fwName)) { char f[24] = ""; strncpy(f, fwName, 23); EEPROM.put(EE_FW, f); EEPROM.commit(); }
#else
  wprefs.getString("fw", last, sizeof last);
  if (strcmp(last, fwName)) wprefs.putString("fw", fwName);
#endif
  if (!strcmp(bootWhy, "soft") && strcmp(last, fwName)) bootWhy = "ota";   // restarted into a new version = code update
  Serial.printf("Start reason: %s\n", bootWhy);
}

// counts quick power ON/OFF. true = open the setup hotspot
bool powerCycleCheck() {
  bool powerOn;
  zapResetKind(powerOn);
  int n = bootGet().n;
  if (!powerOn) { if (n) bootPut(0); return false; }   // crashes, OTA and soft restarts do not count
  n++;
  Serial.printf("Power ON count %d of %d\n", n, POWER_CYCLES);
  bool open = n >= POWER_CYCLES;
  bootPut(open ? 0 : n);
  bootCountOpen = !open;
  return open;
}

void bootCountLoop() {
  if (!bootCountOpen || millis() < BOOT_COUNT_MS) return;
  bootCountOpen = false;
  bootPut(0);
}

void scanNow() {
  int n = WiFi.scanNetworks();
  scanText = "";
  if (n > 40) n = 40;
  bool used[40] = {};
  for (int shown = 0; shown < 15; shown++) {               // strongest first, each name once
    int bi = -1;
    for (int i = 0; i < n; i++)
      if (!used[i] && String(WiFi.SSID(i)).length() && (bi < 0 || WiFi.RSSI(i) > WiFi.RSSI(bi))) bi = i;
    if (bi < 0) break;
    String name = String(WiFi.SSID(bi));
    int rs = WiFi.RSSI(bi);
    for (int i = 0; i < n; i++) if (String(WiFi.SSID(i)) == name) used[i] = true;
    name.replace("\t", " "); name.replace("\n", " ");
    scanText += String(rs) + "\t" + name + "\n";
  }
  WiFi.scanDelete();
}

void startSetup(const String& why) {
  Serial.println("Setup hotspot opens (" + why + "): " + apName() + "  page: http://192.168.4.1");
  mqtt.disconnect();
  setupMode = true; trying = false; tryResult = "idle"; setupDoneAt = 0;
  zapAutoReconnect(false);
  WiFi.disconnect();
  WiFi.mode(WIFI_AP_STA);
  scanNow();
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  if (strlen(SETUP_CODE) < 8 || strlen(SETUP_CODE) > 63) { Serial.println("Setup hotspot NOT opened: setup code must be 8-63 characters (Zapnode.setWiFi)"); return; }
  WiFi.softAP(apName().c_str(), SETUP_CODE);
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", WiFi.softAPIP());                       // every web address goes to the setup page
  setupLastUse = millis();
}

void stopSetup() {
  Serial.println("Setup hotspot closed");
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  zapAutoReconnect(true);
  setupMode = false; setupDoneAt = 0;
  if (WiFi.status() != WL_CONNECTED && hasWifi(0)) wifiConnect(0);
}

// test a new WiFi. The saved ones stay as they are until this one really connects.
void startTry() {
  trying = true; tryStart = millis(); tryResult = "trying";
  Serial.println("WiFi: testing new network " + trySsid);
  WiFi.disconnect();
  WiFi.begin(trySsid.c_str(), tryPass.c_str());
}

void tryLoop() {
  if (tryAt && (long)(millis() - tryAt) >= 0) { tryAt = 0; startTry(); }
  if (!trying) return;
  if (WiFi.status() == WL_CONNECTED) {
    trying = false;
    rememberWifi(trySsid, tryPass);
    tryPass = "";
    tryResult = "ok " + WiFi.localIP().toString();
    Serial.println("WiFi: connected to " + trySsid + ", saved as main");
    pendingWifiNote = "Connected to new WiFi: " + trySsid;
    if (setupMode) setupDoneAt = millis();                   // keep the page 1 min so the phone can show the result
    wifiDownSince = millis();
    return;
  }
  if (millis() - tryStart < TRY_MS) return;
  trying = false; tryPass = ""; tryResult = "fail";
  Serial.println("WiFi: new network did not connect, keeping the old one");
  WiFi.disconnect();
  if (!setupMode && hasWifi(0)) {
    wifiConnect(0);
    pendingWifiNote = "Could not connect to new WiFi '" + trySsid + "', back on '" + String(wcfg.ssid[0]) + "'";
  }
}

void setupLoop() {
  if (setupAt && (long)(millis() - setupAt) >= 0) { setupAt = 0; startSetup("command"); }
  if (!setupMode) return;
  dns.processNextRequest();
  if (setupDoneAt && millis() - setupDoneAt > 60000) { stopSetup(); return; }
  if (!trying && hasWifi(0) && millis() - setupLastUse > SETUP_IDLE_MS) stopSetup();   // brand new board: stays open
}

// normal running: if the WiFi is gone 30 s, try the other saved one (never opens the hotspot by itself)
void wifiLoop() {
  if (setupMode || trying || tryAt) return;
  if (WiFi.status() == WL_CONNECTED) { wifiDownSince = millis(); return; }
  if (everOnline) wifiLost = true;                 // told to the app on the next server connection
  if (millis() - wifiDownSince < 30000) return;
  int next = (wifiSlot == 0 && hasWifi(1)) ? 1 : 0;
  if (hasWifi(next)) wifiConnect(next);
  else wifiDownSince = millis();
}

String wifiText() {
  String s = "WiFi main: " + (hasWifi(0) ? String(wcfg.ssid[0]) : String("(none)"));
  s += "\nWiFi backup: " + (hasWifi(1) ? String(wcfg.ssid[1]) : String("(none)"));
  if (WiFi.status() == WL_CONNECTED) s += "\nConnected to " + WiFi.SSID() + ", signal " + String(WiFi.RSSI()) + " dBm, IP " + WiFi.localIP().toString();
  else s += "\nNot connected";
  if (setupMode) s += "\nSetup hotspot open: " + apName();
  return s;
}

// WIFI ... (the text after "WIFI", case kept as typed: WiFi names and passwords are case sensitive)
String wifiCommand(String rest) {
  rest.trim();
  String up = rest; up.toUpperCase();
  if (!rest.length()) return wifiText();
  if (up == "FORGET 2") { memset(wcfg.ssid[1], 0, 33); memset(wcfg.pass[1], 0, 65); saveWifi(); return "Backup WiFi removed\n" + wifiText(); }
  if (up == "SETUP") { setupAt = millis() + 1500; return "Setup hotspot opens in 2 s: " + apName() + ". The app loses contact until WiFi is set."; }
  int bar = rest.indexOf('|');
  if (bar < 1) return "Use: WIFI name|password   (WIFI, WIFI FORGET 2, WIFI SETUP)";
  String ss = rest.substring(0, bar), pw = rest.substring(bar + 1);
  if (ss.length() > 32) return "WiFi name too long (max 32)";
  if (pw.length() && (pw.length() < 8 || pw.length() > 63)) return "WiFi password must be 8-63 characters (or empty for an open WiFi)";
  if (trying || tryAt) return "Already testing a WiFi, wait 30 s";
  trySsid = ss; tryPass = pw; tryAt = millis() + 1500;
  return "Testing WiFi '" + ss + "' for 25 s. If it works it becomes the main WiFi; if not, back to '" + String(wcfg.ssid[0]) + "'.";
}

// ---------- setup page (only while the setup hotspot is open) ----------
const char SETUP_PAGE[] PROGMEM = R"HTML(<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>WiFi setup</title>
<style>body{margin:0;padding:16px;font-family:system-ui,sans-serif;background:#0f172a;color:#e2e8f0}
h2{margin:4px 0 2px}small{color:#94a3b8}.n{display:flex;justify-content:space-between;padding:12px;margin:6px 0;border-radius:10px;background:#1e293b;cursor:pointer}
.n:active{background:#334155}input{font-size:16px;padding:12px;width:100%;box-sizing:border-box;border-radius:10px;border:0;margin:6px 0}
button{font-size:17px;padding:13px;margin:6px 0;width:100%;border:0;border-radius:10px;background:#0d9488;color:#fff}
.g{background:#334155}#st{padding:12px;border-radius:10px;background:#1e293b;margin-top:10px;white-space:pre-wrap}</style></head>
<body><h2>WiFi setup</h2><small id="fw"></small>
<p>Choose your WiFi network:</p><div id="l">...</div>
<button class="g" onclick="scan(1)">Scan again</button>
<input id="s" placeholder="WiFi name" maxlength="32" autocapitalize="off" autocorrect="off">
<input id="p" type="password" placeholder="WiFi password" maxlength="63">
<label><input type="checkbox" style="width:auto" onchange="p.type=this.checked?'text':'password'"> Show password</label>
<button onclick="save()">Save</button><div id="st">The device keeps working during setup.</div>
<script>
var scan=function(n){l.textContent='...';fetch('/wifi/scan'+(n?'?new=1':'')).then(r=>r.text()).then(t=>{l.textContent='';
t.split('\n').forEach(x=>{if(!x)return;var i=x.indexOf('\t'),d=document.createElement('div');d.className='n';
var a=document.createElement('span');a.textContent=x.slice(i+1);var b=document.createElement('span');var r=+x.slice(0,i);
b.textContent=r>-60?'||||':r>-70?'|||':r>-80?'||':'|';d.append(a,b);d.onclick=()=>{s.value=a.textContent;p.focus()};l.append(d)});
if(!l.children.length)l.textContent='No networks found. Type the WiFi name below.'})}
var save=function(){if(!s.value)return;var f=new FormData();f.append('s',s.value);f.append('p',p.value);
st.textContent='Connecting... (up to 25 seconds)';fetch('/wifi/save',{method:'POST',body:new URLSearchParams(f)})
.then(r=>r.text()).then(t=>{if(t!='ok'){st.textContent=t;return}setTimeout(poll,3000)}).catch(()=>setTimeout(poll,3000))}
var poll=function(){fetch('/wifi/state').then(r=>r.text()).then(t=>{if(t=='trying')return setTimeout(poll,2000);
st.textContent=t.startsWith('ok')?'Connected! The device is now on the new WiFi. IP '+t.slice(3)+'\nThis hotspot will close in 1 minute.'
:'Could not connect. Check the WiFi name and password, then Save again. The previous WiFi is still saved.'}).catch(()=>setTimeout(poll,2000))}
fw.textContent=location.host;scan(0)
</script></body></html>)HTML";

void setupWeb() {
  server.on("/", [] {
    if (!setupMode) { localPage(); return; }
    setupLastUse = millis(); server.send_P(200, "text/html", SETUP_PAGE);
  });
  server.on("/wifi/scan", [] {
    if (!setupMode) { server.send(404, "text/plain", "Not found"); return; }
    setupLastUse = millis();
    if (server.hasArg("new") && !trying) scanNow();
    server.send(200, "text/plain", scanText);
  });
  server.on("/wifi/save", HTTP_POST, [] {
    if (!setupMode) { server.send(404, "text/plain", "Not found"); return; }
    setupLastUse = millis();
    String ss = server.arg("s"), pw = server.arg("p");
    ss.trim();
    if (!ss.length() || ss.length() > 32) { server.send(200, "text/plain", "Enter the WiFi name (max 32 characters)"); return; }
    if (pw.length() && (pw.length() < 8 || pw.length() > 63)) { server.send(200, "text/plain", "The WiFi password must be 8-63 characters"); return; }
    if (trying || tryAt) { server.send(200, "text/plain", "Still testing the previous WiFi, please wait"); return; }
    trySsid = ss; tryPass = pw; tryResult = "trying"; tryAt = millis() + 500;
    server.send(200, "text/plain", "ok");
  });
  server.on("/wifi/state", [] {
    if (!setupMode) { server.send(404, "text/plain", "Not found"); return; }
    setupLastUse = millis();
    server.send(200, "text/plain", tryResult);
  });
  server.onNotFound([] {                       // in setup, phones check these addresses to find a "sign in" page
    if (!setupMode) { server.send(404, "text/plain", "Not found"); return; }
    server.sendHeader("Location", "http://192.168.4.1/", true);
    server.send(302, "text/plain", "");
  });
  server.begin();
}

void startWiFi() {
  loadWifi();
  bool openSetup = powerCycleCheck();
  WiFi.persistent(false);                         // our own flash keeps the WiFi, not the SDK
  WiFi.mode(WIFI_STA);
  zapSetHostname(MQTT_ID);
  zapAutoReconnect(true);
  setupWeb();
  if (openSetup) { startSetup("5x power ON/OFF"); return; }
  if (!hasWifi(0)) { startSetup("no WiFi saved"); return; }
  wifiConnect(0);
}

void onCommand(String c) {
  c.trim();
  if (cmdFrom.length()) {                           // local page / Bluetooth: no code update, no WiFi change
    String u = c; u.toUpperCase();
    if (u.startsWith("OTA") || (u.startsWith("WIFI ") && u != "WIFI") || u.startsWith("SCHEDJSON")) { reply("This command works only from the app or USB serial"); return; }
  }
  if (c.length() >= 9 && c.substring(0, 9).equalsIgnoreCase("SCHEDJSON")) {   // timers from the app (case kept)
    String j = c.substring(9); j.trim(); reply(schedCommand(j)); sendState(); return;
  }
  if (ota.command(c)) return;                       // "OTA ..." = code update from the app
  if (c.length() >= 4 && c.substring(0, 4).equalsIgnoreCase("WIFI") && (c.length() == 4 || c[4] == ' ')) {
    if (linkType != LINK_WIFI) { reply(String("This board uses ") + linkName() + ", not WiFi"); return; }
    reply(wifiCommand(c.substring(4))); return;     // case kept: WiFi names and passwords
  }
  c.toUpperCase();
  if (c.startsWith("PIN ")) reply(pinCommand(c));
  else if (c.startsWith("WATCH ")) reply(watchCommand(c));
  else if (c == "AUTO" || c.startsWith("AUTO ")) reply(autoCommand(c));
  else if (c == "LED ON")  { led = true;  digitalWrite(LED_PIN, LED_ON_LEVEL); reply("LED is ON"); }
  else if (c == "LED OFF") { led = false; digitalWrite(LED_PIN, !LED_ON_LEVEL); reply("LED is OFF"); }
  else if (c == "RESTART" || c == "REBOOT") { restartAt = millis() + 1500; reply("Restarting, back online in about 30 s"); return; }
  else if (c == "LOCAL") reply(localText());
  else if (c == "SCHED") reply(schedList());
  else if (c == "SCHED CLEAR") reply(schedClear());
  else if (c == "STATUS") reply(String(fwName) + ", " + linkName() + " " + netRssi() + " dBm, up " + millis() / 60000 + " min");
  else if (userCommand(c)) {}
  else reply("Unknown: " + c);
  sendState();
}

void onMqtt(char* topic, byte* p, unsigned int len) {
  if (ota.handle(topic, p, len)) return;           // pieces of new code
  if (tCmd == topic) { String c; c.reserve(len); for (unsigned i = 0; i < len; i++) c += (char)p[i]; onCommand(c); }
}

bool plainLogin = false;          // logged in with the plain key because the clock was not set
unsigned long clockAskedAt = 0;
void startClock() {
  clockAskedAt = millis();
#if defined(ZAP_PICO)
  NTP.begin("pool.ntp.org", "time.google.com");
#else
  configTime(0, 0, "pool.ntp.org", "time.google.com");   // UTC clock for the rolling code
#endif
}

void connectMqtt() {
  static unsigned long lastTry = 0, waitMs = 5000;
  if (mqtt.connected()) {
    waitMs = 5000;
    if (plainLogin && time(nullptr) > 1700000000) {          // clock is set now: log in again with the rolling code
      plainLogin = false; Serial.println("Clock set, logging in again with the rolling code");
      mqtt.disconnect(); lastTry = 0;
    }
    return;
  }
  if (millis() - lastTry < waitMs) return;
  lastTry = millis();
  if (everOnline || millis() > 60000) waitMs = waitMs < 60000 ? waitMs * 2 : 60000;   // internet down: try less often, local page stays fast
  Serial.print("MQTT… ");
  String will = "{\"online\":false}";
  String pw = otpPassword(MQTT_ID, MQTT_PASS, (uint32_t)time(nullptr));
  bool code = pw.length() > 0;
  if (!code && millis() - clockAskedAt > 30000) { if (linkType == LINK_SIM) { clockAskedAt = millis(); linkClock(); } else startClock(); }   // no answer yet: ask the time servers again
  if (!code && millis() < 60000) { Serial.println("waiting for clock"); return; }   // give NTP time (slow networks)
  if (!code) pw = MQTT_PASS;                      // clock still not set: plain key (refused if the app says "rolling code only")
  plainLogin = !code;
#if defined(ZAP_BEARSSL)
  if (useTls && linkType != LINK_SIM) net.setX509Time(time(nullptr));   // certificate dates are checked with the NTP clock
#endif
  uint32_t nowUtc = (uint32_t)time(nullptr);
  if (useTls && linkCertTime && nowUtc > 1700000000) linkCertTime(nowUtc);   // never a 1970 date: the certificate would look "not yet valid"
  if (mqtt.connect(MQTT_ID, MQTT_ID, pw.c_str(), tState.c_str(), 1, true, will.c_str())) {
    Serial.println(code ? "connected (rolling code)" : "connected (plain key, clock not set yet)");
    mqtt.subscribe(tCmd.c_str(), 1);
    ota.subscribe();
    netSent = false; everOnline = true;
    sendState();
    if (offlineNote.length()) { mqtt.publish(tReply.c_str(), ("Changed on the board while the server was not reachable: " + String(offlineCut ? "(older ones left out) " : "") + offlineNote).c_str()); offlineNote = ""; offlineCut = false; }
  } else {
    Serial.printf("failed (%d), wrong ID or key?\n", mqtt.state());
    if (linkType != LINK_SIM) {
#if defined(ZAP_ESP32)
      char e[100]; if (useTls && net.lastError(e, sizeof e)) Serial.printf("TLS: %s\n", e);
#else
      char e[100]; if (useTls && net.getLastSSLError(e, sizeof e)) Serial.printf("TLS: %s\n", e);
#endif
    }
  }
}

void zapSetup() {
#if defined(ZAP_EEPROM)
  EEPROM.begin(EE_SIZE2);                         // 0-255 WATCH/AUTO, 256 power ON count, 272 WiFi, 512 timers, 1536 last ON/OFF
#endif
  pinMode(LED_PIN, OUTPUT);
  for (int p = 0; p < ZAP_PINS; p++) { pinVal[p] = lowOn[p] ? 0 : -1; pinOut[p] = lowOn[p]; watchMode[p] = 0; }   // activeLow pins: OFF, in the state
  loadRules();                                    // saved WATCH pins and AUTO rules (relays start OFF)
  schedLoad();                                    // timers from the app (they wait for the clock)
  lastLoad();                                     // last ON/OFF of each switch (back at the first run())
  Serial.println(autoCommand("AUTO LIST"));
  tState = String("dev/") + MQTT_ID + "/state";
  tCmd   = String("dev/") + MQTT_ID + "/cmd";
  tReply = String("dev/") + MQTT_ID + "/reply";
  tLoc   = String("dev/") + MQTT_ID + "/loc";
  if (linkType == LINK_WIFI) startWiFi();         // saved WiFi, or the setup hotspot
  else {
    if (linkType == LINK_ETH) setupWeb();         // Ethernet: local page on the cable network too
    Serial.printf("Internet link: %s\n", linkName());
  }
  localSetup();                                   // local page + local API (+ Bluetooth when ZAPNODE_BLE)
  bootReason();                                   // power cut / crash / update / restart, for the app
  if (linkType != LINK_SIM) startClock();         // UTC clock for the rolling code (SIM: from the mobile network)
  if (linkType == LINK_SIM && linkPrepare) linkPrepare();
  if (linkType == LINK_SIM) {                     // SIM: client given by Zapnode.useSim (encrypted on the board when a CA is set)
    mqtt.setClient(*linkClient);
    mqtt.setServer(MQTT_HOST, useTls ? 8883 : 1883);
    if (!useTls) Serial.println("WARNING: no CA certificate given, connection is NOT encrypted (port 1883)");
  } else if (useTls) {
#if defined(ZAP_BEARSSL)
    caList = new BearSSL::X509List(CA_CERT);
    net.setTrustAnchors(caList);
    net.setBufferSizes(16384, 1024);           // server sends up to 16 KB records
#else
    net.setCACert(CA_CERT);
#endif
    mqtt.setClient(net);
    mqtt.setServer(MQTT_HOST, 8883);
  } else {
    mqtt.setClient(plainNet);
    mqtt.setServer(MQTT_HOST, 1883);
    Serial.println("WARNING: no CA certificate given, connection is NOT encrypted (port 1883)");
  }
  mqtt.setCallback(onMqtt);
  mqtt.setKeepAlive(60);                          // 60 s: slow SIM / WiFi links (and simulators) don't drop the connection
  mqtt.setSocketTimeout(30);                      // TLS start can take long on slow boards (Pico W) and links
#if defined(ESP8266)
  mqtt.setBufferSize(2200);
  ota.begin(mqtt, MQTT_ID, 2048);
#else
  mqtt.setBufferSize(4200);
  ota.begin(mqtt, MQTT_ID, 4096);
#endif
  Serial.println(String("Started ") + fwName);
}

void zapLoop() {
  if (restartAt && (long)(millis() - restartAt) >= 0) { Serial.println("Restart (command)"); if (mqtt.connected()) mqtt.disconnect(); delay(100); zapRestart(); }
  checkPins();                                    // WATCH + AUTO run even with no WiFi
  static bool restored = false;
  if (!restored) { restored = true; lastRestore(); }   // after a power cut: switches back as they were (your setup() is done now)
  schedLoop();                                    // timers from the app run even with no WiFi (clock needed)
  lastLoop();                                     // saves the last ON/OFF to flash
  refreshPins();                                  // p<n> = the real pin
  static String line;                             // the same commands can be typed in the Serial Monitor
  while (Serial.available()) { char ch = Serial.read(); if (ch == '\n' || ch == '\r') { if (line.length()) onCommand(line); line = ""; } else if (line.length() < 1024) line += ch; }
  if (hasLocalPage()) server.handleClient();      // setup page, or the local page when on WiFi / Ethernet
  if (linkType == LINK_WIFI) { setupLoop(); tryLoop(); wifiLoop(); bootCountLoop(); }
  localLoop();                                    // mDNS name, Bluetooth commands (work with no internet)
  if (linkType != LINK_WIFI && !netUp()) { linkLoop(); delay(5); return; }
  if (setupMode || trying || !netUp()) { delay(5); return; }
  connectMqtt();
  if (pendingWifiNote.length() && mqtt.connected()) { reply(pendingWifiNote); pendingWifiNote = ""; }
  mqtt.loop();
  ota.loop();
  if (mqtt.connected() && !ota.busy() && (stateDue || millis() - lastState > (linkType == LINK_SIM ? 300000UL : 30000UL))) { stateDue = false; sendState(); }
}


#include "ZapnodeLocal.h"                         // local page + local API + Bluetooth (no internet needed)

// your commands: "FAN ON", "FAN OFF", "SPEED 128" (the server sends commands in capitals)
bool userCommand(const String& c) {
  int sp = c.indexOf(' ');
  String name = sp > 0 ? c.substring(0, sp) : c, arg = sp > 0 ? c.substring(sp + 1) : "";
  arg.trim();
  for (int i = 0; i < nUserCmds; i++) {
    UserCmd& u = userCmds[i];
    if (!name.equalsIgnoreCase(u.name)) continue;
    String key = u.name; key.toLowerCase();
    if (u.onOff && (arg.equalsIgnoreCase("ON") || arg.equalsIgnoreCase("OFF"))) {
      bool on = arg.equalsIgnoreCase("ON");
      u.onOff(on); userSet(key, on ? "true" : "false");
      { String k = u.name; k.toUpperCase(); rememberSwitch(k.length() > 12 ? k.substring(0, 12) : k, on); }
      reply(u.name + " is " + (on ? "ON" : "OFF")); return true;
    }
    if (u.onNum && arg.length() && (isDigit(arg[0]) || arg[0] == '-')) {
      int v = arg.toInt();
      u.onNum(v); userSet(key, String(v));
      reply(u.name + " is " + String(v)); return true;
    }
  }
  if (userText) { String r = userText(c); if (r.length()) { reply(r); return true; } }
  return false;
}

}  // namespace zapnode_impl

class ZapnodeClass {
 public:
  // WiFi for the very first start (later it lives on the board; the setup hotspot changes it).
  // setupCode = password of the setup hotspot, 8-63 characters.
  void setWiFi(const char* ssid, const char* pass, const char* setupCode) {
    zapnode_impl::WIFI_NAME = ssid; zapnode_impl::WIFI_PASS = pass; zapnode_impl::SETUP_CODE = setupCode;
  }
  // your server and its certificate (app: Device settings > Encryption > ca.pem). No certificate = not encrypted.
  void setServer(const char* host, const char* caPem = nullptr) {
    zapnode_impl::MQTT_HOST = host;
    zapnode_impl::CA_CERT = caPem ? caPem : "";
    zapnode_impl::useTls = caPem && strstr(caPem, "BEGIN CERTIFICATE");
  }
  // local control with no internet (on by default): local page http://<board IP>/ or http://<ID>.local/
  // and Bluetooth (with #define ZAPNODE_BLE). Login = your setup code, or set another one here (8-63 characters).
  void setLocal(bool on, const char* code = nullptr) { zapnode_impl::localOn = on; if (code) zapnode_impl::localCode = code; }
  // your own version name, shown in the app (default "zapnode-<library version>")
  void setVersion(const char* v) { zapnode_impl::fwName = v; }
  // relay modules that switch ON with LOW (most 1/2/4/8-relay boards): call once in setup(), before begin().
  // The pin starts OFF (HIGH), and the app's "PIN 26 ON" then drives LOW, so no "reversed" tick is needed in the app.
  void activeLow(int pin) {
    if (pin < 0 || pin >= zapnode_impl::ZAP_PINS || !zapnode_impl::pinOk(pin)) { Serial.printf("activeLow: GPIO %d can't be used\n", pin); return; }
    zapnode_impl::lowOn[pin] = true; zapnode_impl::pinOut[pin] = true; pinMode(pin, OUTPUT); digitalWrite(pin, HIGH);
  }
  // clock module (RTC, e.g. DS3231/DS1307): timers on the board need the time. After a power cut with no internet
  // the board has no time, so give it yours: Zapnode.setTime(rtc.now().unixtime()) (UTC seconds) in setup().
  // Internet time always wins when it comes. Zapnode.utcTime() = internet time now (0 = not yet), to set your RTC.
  // a switch that must stay OFF after a power cut (heater, pump, motor): Zapnode.startOff(26) or startOff("PUMP").
  // Timers that started while the board was off do not switch it ON either; the next timer start does.
  void startOff(int pin) { startOff(("P" + String(pin)).c_str()); }
  void startOff(const char* name) {
    using namespace zapnode_impl;
    String k = name; k.toUpperCase(); if (k.length() > 12) k = k.substring(0, 12);
    if (nOffKeys < LAST_MAX && !isOffKey(k)) { strncpy(offKeys[nOffKeys], k.c_str(), 12); offKeys[nOffKeys][12] = 0; nOffKeys++; }
  }
  // GPS trackers: position for the app's map (device type "GPS tracker" in the app). Speed km/h, course 0-359.
  // Send every 10 s while moving, every 60 s when parked. Returns false when the server is not connected.
  bool sendLocation(double lat, double lon, float speed = 0, float course = 0, int sats = 0) {
    using namespace zapnode_impl;
    if (!mqtt.connected() || isnan(lat) || isnan(lon) || (lat == 0 && lon == 0)) return false;
    char b[128];
    snprintf(b, sizeof b, "{\"lat\":%.6f,\"lon\":%.6f,\"spd\":%.0f,\"crs\":%.0f,\"sats\":%d}", lat, lon,
             isnan(speed) ? 0.0f : speed, isnan(course) ? 0.0f : course, sats);
    return mqtt.publish(tLoc.c_str(), b);
  }
  // 1.2.0 SIM modem instead of WiFi (SIM800L, SIM7600, A7670, SIM7000 ...). In your sketch, BEFORE #include <Zapnode.h>:
  //   #define TINY_GSM_MODEM_SIM800   (your modem, see TinyGSM)   and   #define ZAPNODE_SIM
  // Then: TinyGsm modem(SerialAT); TinyGsmClient gsm(modem);  and in setup(), before begin():
  //   Zapnode.useSim(modem, gsm, "your.apn");   (APN user/password if your SIM needs them)
  // The connection is encrypted on the board itself (library "ESP_SSLClient"), so even a 2G SIM800 uses port 8883.
  // Board clock comes from the mobile network. State is sent every 5 min (and on every change) to save data.
#if defined(ZAPNODE_SIM)
  template <class M, class C>
  void useSim(M& modem, C& gsm, const char* apn, const char* user = "", const char* pass = "") {
    using namespace zapnode_impl;
    static ESP_SSLClient tls;
    static const char *sApn, *sUser, *sPass;
    sApn = apn; sUser = user; sPass = pass;
    M* m = &modem;
    linkType = LINK_SIM;
    linkUp = [m] { return m->isGprsConnected(); };
    linkKeep = [m] {
      if (!m->isNetworkConnected()) { Serial.println("SIM: no mobile network yet (signal? SIM card?)"); return; }   // quick check, no long wait in loop()
      if (!m->isGprsConnected()) { Serial.print("SIM: data connection... "); Serial.println(m->gprsConnect(sApn, sUser, sPass) ? "OK" : "failed (APN?)"); }
    };
    linkRssi = [m] { int q = m->getSignalQuality(); return (q > 0 && q < 32) ? -113 + 2 * q : 0; };
    linkIp = [m] { return m->getLocalIP(); };
    linkTime = [m] {
      int y = 0, mo, d, h, mi, se; float tz;
      bool ok = m->getNetworkTime(&y, &mo, &d, &h, &mi, &se, &tz) && y >= 2024;   // network time (NITZ) first: no data used
      if (!ok) { m->NTPServerSync("pool.ntp.org", 0); ok = m->getNetworkTime(&y, &mo, &d, &h, &mi, &se, &tz) && y >= 2024; }
      if (!ok) return (uint32_t)0;
      return civilToUtc(y, mo, d, h, mi, se) - (int32_t)lroundf(tz * 3600.0f);   // modem time is local: back to UTC
    };
    linkCertTime = [](uint32_t t) { tls.setX509Time(t); };
    linkPrepare = [&gsm] {                        // called in begin(), when the CA from setServer() is known
      if (useTls) {
        tls.setClient(&gsm, true);
        tls.setCACert(CA_CERT);
        tls.setBufferSizes(16384, 1024);         // the server sends up to 16 KB blocks
        tls.setTimeout(30);                      // slow mobile links
        linkClient = &tls;
      } else linkClient = &gsm;
    };
  }
#endif
  // 1.2.0 Ethernet instead of WiFi (ESP32: WT32-ETH01, LAN8720 boards, W5500, PoE boards).
  // Start the cable yourself in setup() (ETH.begin(...) for your board), then Zapnode.useEthernet(ETH) before begin().
  // Everything works as on WiFi: encryption, internet clock, local page at http://<board IP>/.
  template <class E>
  void useEthernet(E& eth) {
    using namespace zapnode_impl;
    E* e = &eth;
    linkType = LINK_ETH;
    linkUp = [e] { return e->linkUp() && e->localIP() != IPAddress(0, 0, 0, 0); };
    linkIp = [e] { return e->localIP().toString(); };
    linkRssi = [] { return 0; };
    linkKeep = nullptr;                          // the Ethernet driver reconnects by itself
  }
  void setTime(uint32_t utcSeconds) { zapnode_impl::manualTime = utcSeconds; zapnode_impl::manualAt = millis(); }
  uint32_t utcTime() { time_t t = time(nullptr); return t > 1700000000 ? (uint32_t)t : 0; }
  void onCommand(const char* name, std::function<void(bool)> fn) { add(name).onOff = fn; }
  void onValue(const char* name, std::function<void(int)> fn) { add(name).onNum = fn; }
  // any other command; return a reply text, or "" if it is not yours
  void onText(std::function<String(const String&)> fn) { zapnode_impl::userText = fn; }
  void begin(const char* id, const char* key) {
    zapnode_impl::MQTT_ID = id; zapnode_impl::MQTT_PASS = key;
    zapnode_impl::useTls = zapnode_impl::useTls || false;
    zapnode_impl::zapSetup();
  }
  void run() { zapnode_impl::zapLoop(); runTimers(); nPass = 0; started = true; }
  // NaN / inf (a sensor that did not answer) is sent as null: the app shows "no reading"
  void send(const char* key, float v, int decimals = 1) {
    if (isnan(v) || isinf(v)) { zapnode_impl::userSet(key, "null"); return; }
    zapnode_impl::userSet(key, String(v, decimals));
  }
  void send(const char* key, int v) { zapnode_impl::userSet(key, String(v)); }
  void send(const char* key, const char* text) {
    String t = text;
    if (t.length() > 200) { Serial.printf("Zapnode: text of \"%s\" is cut to 200 characters (server limit)\n", key); t = t.substring(0, 200); }
    for (unsigned i = 0; i < t.length(); i++) if ((uint8_t)t[i] < 32) t[i] = ' ';   // no line breaks or tabs in a value
    t.replace("\\", "\\\\"); t.replace("\"", "\\\"");
    zapnode_impl::userSet(key, "\"" + t + "\"");
  }
  void setState(const char* key, bool on) { String k = key; k.toLowerCase(); zapnode_impl::userSet(k, on ? "true" : "false"); }
  void reply(const String& text) { zapnode_impl::reply(text); }
  bool connected() { return zapnode_impl::mqtt.connected(); }
  // run fn every ms milliseconds (up to 8 timers), without delay(). Call it in setup() (best) or in loop().
  // In loop(): call Zapnode.run() first, then every(). The same call comes back each pass: the n-th call
  // with a period matches the n-th loop timer with that period, so two timers with the same period both run.
  void every(unsigned long ms, std::function<void()> fn) {
    if (!started) { if (nTimers < 8) timers[nTimers++] = { ms, millis(), fn, false }; return; }   // from setup()
    int seen = 0;
    for (int i = 0; i < nTimers; i++)
      if (timers[i].fromLoop && timers[i].ms == ms && seen++ == (int)passCount(ms)) { bumpPass(ms); return; }
    if (nTimers < 8) { timers[nTimers++] = { ms, millis(), fn, true }; bumpPass(ms); }
  }
 private:
  struct Timer { unsigned long ms, last; std::function<void()> fn; bool fromLoop; };
  bool started = false;            // run() was called once: every() calls now come from loop()
  Timer timers[8]; int nTimers = 0;
  struct Pass { unsigned long ms; uint8_t n; };   // every() calls seen per period since the last run()
  Pass pass[8]; int nPass = 0;
  uint8_t passCount(unsigned long ms) { for (int i = 0; i < nPass; i++) if (pass[i].ms == ms) return pass[i].n; return 0; }
  void bumpPass(unsigned long ms) {
    for (int i = 0; i < nPass; i++) if (pass[i].ms == ms) { pass[i].n++; return; }
    if (nPass < 8) pass[nPass++] = { ms, 1 };
  }
  zapnode_impl::UserCmd& add(const char* name) {
    using namespace zapnode_impl;
    for (int i = 0; i < nUserCmds; i++) if (userCmds[i].name.equalsIgnoreCase(name)) return userCmds[i];
    if (nUserCmds < 16) { userCmds[nUserCmds].name = name; return userCmds[nUserCmds++]; }
    return userCmds[15];
  }
  void runTimers() {
    unsigned long now = millis();
    for (int i = 0; i < nTimers; i++) if (now - timers[i].last >= timers[i].ms) { timers[i].last = now; timers[i].fn(); }
  }
};

ZapnodeClass Zapnode;
