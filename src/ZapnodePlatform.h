// ZapnodePlatform.h: everything that is different per board family lives here, so the rest of
// the library (commands, values, timers, WATCH/AUTO rules, rolling code) is the same on every board.
//   ESP32 family : ESP32, ESP32-S2, ESP32-S3, ESP32-C3, ESP32-C6   (Arduino-ESP32 core 2.x and 3.x+)
//   ESP8266      : NodeMCU, Wemos D1 mini, ESP-01 / ESP-01S, ESP-12
//   Pico W       : Raspberry Pi Pico W / Pico 2 W (Arduino core "Raspberry Pi Pico/RP2040" by Earle Philhower)
#pragma once
#include <Arduino.h>

#if defined(ESP8266)
  #define ZAP_FAMILY "ESP8266"
  #define ZAP_ESP8266 1
  #include <ESP8266WiFi.h>
  #include <EEPROM.h>
  #include <ESP8266WebServer.h>
  #include <ESP8266mDNS.h>
  typedef ESP8266WebServer ZapWebServer;
  #define ZAP_EEPROM 1            // settings live in the emulated EEPROM (0-511)
  #define ZAP_BEARSSL 1           // TLS = BearSSL
#elif defined(ARDUINO_ARCH_RP2040)
  #if !defined(ARDUINO_RASPBERRY_PI_PICO_W) && !defined(ARDUINO_RASPBERRY_PI_PICO_2W) && !defined(PICO_CYW43_SUPPORTED)
    #error "Zapnode: this RP2040/RP2350 board has no WiFi. Use a Pico W / Pico 2 W."
  #endif
  #define ZAP_FAMILY "PicoW"
  #define ZAP_PICO 1
  #include <WiFi.h>
  #include <WiFiClientSecure.h>
  #include <EEPROM.h>
  #include <WebServer.h>
  #include <LEAmDNS.h>
  #include <LittleFS.h>
  #include <pico/unique_id.h>
  typedef WebServer ZapWebServer;
  #define ZAP_EEPROM 1
  #define ZAP_BEARSSL 1
#elif defined(ESP32)
  #if defined(CONFIG_IDF_TARGET_ESP32S2)
    #define ZAP_FAMILY "ESP32-S2"
  #elif defined(CONFIG_IDF_TARGET_ESP32S3)
    #define ZAP_FAMILY "ESP32-S3"
  #elif defined(CONFIG_IDF_TARGET_ESP32C3)
    #define ZAP_FAMILY "ESP32-C3"
  #elif defined(CONFIG_IDF_TARGET_ESP32C6)
    #define ZAP_FAMILY "ESP32-C6"
  #else
    #define ZAP_FAMILY "ESP32"
  #endif
  #define ZAP_ESP32 1
  #include <WiFi.h>
  #include <WiFiClientSecure.h>
  #include <Preferences.h>
  #include <WebServer.h>
  #include <ESPmDNS.h>
  #include "esp_system.h"
  typedef WebServer ZapWebServer;
#else
  #error "Zapnode 1.0 runs on ESP32 (all kinds), ESP8266 and Raspberry Pi Pico W. Other boards come in later versions."
#endif

namespace zapnode_impl {

// ---------- pins the app may use ----------
// ZAP_PINS = size of the pin tables. BLOCKED = can't be switched from the app (flash, USB, serial,
// WiFi chip, input-only). BLOCKED_IN = can't even be read/watched.
#if defined(ZAP_ESP8266)
  const int ZAP_PINS = 17;
  const int BLOCKED[]    = {1, 3, 6, 7, 8, 9, 10, 11};                  // serial + flash
  const int BLOCKED_IN[] = {1, 3, 6, 7, 8, 9, 10, 11};
#elif defined(ZAP_PICO)
  const int ZAP_PINS = 29;                                             // GPIO 0-28
  const int BLOCKED[]    = {23, 24, 25};                               // used by the WiFi chip
  const int BLOCKED_IN[] = {23, 24, 25};
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
  const int ZAP_PINS = 49;                                             // GPIO 0-48
  const int BLOCKED[]    = {19, 20, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 43, 44};   // USB, flash, PSRAM (N8R8/N16R8), serial
  const int BLOCKED_IN[] = {19, 20, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 43, 44};
#elif defined(CONFIG_IDF_TARGET_ESP32S2)
  const int ZAP_PINS = 47;                                             // GPIO 0-46
  const int BLOCKED[]    = {19, 20, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 43, 44, 46};   // USB, flash/PSRAM, serial, 46 input-only
  const int BLOCKED_IN[] = {19, 20, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 43, 44};
#elif defined(CONFIG_IDF_TARGET_ESP32C3)
  const int ZAP_PINS = 22;                                             // GPIO 0-21
  const int BLOCKED[]    = {11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21};   // flash, USB, serial
  const int BLOCKED_IN[] = {11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21};
#elif defined(CONFIG_IDF_TARGET_ESP32C6)
  const int ZAP_PINS = 24;                                             // GPIO 0-23
  const int BLOCKED[]    = {12, 13, 16, 17};                           // USB, serial
  const int BLOCKED_IN[] = {12, 13, 16, 17};
#elif defined(ZAP_ESP32) && (defined(CONFIG_IDF_TARGET_ESP32) || !defined(CONFIG_IDF_TARGET))
  const int ZAP_PINS = 40;                                             // GPIO 0-39 (classic ESP32)
  const int BLOCKED[]    = {1, 3, 6, 7, 8, 9, 10, 11, 34, 35, 36, 37, 38, 39};   // serial, flash, input-only
  const int BLOCKED_IN[] = {1, 3, 6, 7, 8, 9, 10, 11};                 // 34-39 can be READ / WATCHed (no pull-up there)
#else
  #error "Zapnode: unknown ESP32 chip, add its pin table in ZapnodePlatform.h"
#endif

inline bool zapInputOnly(int p) {
#if defined(ZAP_ESP32) && (defined(CONFIG_IDF_TARGET_ESP32) || !defined(CONFIG_IDF_TARGET))
  return p >= 34 && p <= 39;
#elif defined(CONFIG_IDF_TARGET_ESP32S2)
  return p == 46;
#else
  return false;
#endif
}

// inside pull-down: ESP8266 only on GPIO 16; ESP32 not on input-only pins; Pico on all pins
inline bool zapCanPullDown(int p) {
#if defined(ZAP_ESP8266)
  return p == 16;
#else
  return !zapInputOnly(p);
#endif
}

inline void zapPinWatch(int p, int mode) {      // 1 plain, 2 pull-up, 3 pull-down
#if defined(ZAP_ESP8266)
  if (mode == 3 && p == 16) pinMode(p, INPUT_PULLDOWN_16);
  else pinMode(p, mode == 2 && p != 16 ? INPUT_PULLUP : INPUT);
#else
  pinMode(p, mode == 2 && !zapInputOnly(p) ? INPUT_PULLUP : mode == 3 && !zapInputOnly(p) ? INPUT_PULLDOWN : INPUT);
#endif
}

// built-in LED for the "LED ON / LED OFF" commands
#if defined(ZAP_PICO)
  const int LED_PIN = LED_BUILTIN;            // on the WiFi chip, works with digitalWrite
  const int LED_ON_LEVEL = HIGH;
#elif defined(ZAP_ESP8266)
  const int LED_PIN = 2;
  const int LED_ON_LEVEL = LOW;               // NodeMCU / Wemos built-in LED lights on LOW
#elif defined(LED_BUILTIN) && !defined(RGB_BUILTIN)
  const int LED_PIN = LED_BUILTIN;
  const int LED_ON_LEVEL = HIGH;
#else
  const int LED_PIN = 2;
  const int LED_ON_LEVEL = HIGH;
#endif

// ---------- start reason ----------
// kind: "power" | "crash" | "soft" | "other"; powerOn = counts for the 5x power ON/OFF setup trick
inline const char* zapResetKind(bool& powerOn) {
#if defined(ZAP_ESP8266)
  int r = ESP.getResetInfoPtr()->reason;
  powerOn = r == REASON_DEFAULT_RST || r == REASON_EXT_SYS_RST;
  return (r == REASON_DEFAULT_RST || r == REASON_EXT_SYS_RST) ? "power"
       : (r == REASON_WDT_RST || r == REASON_EXCEPTION_RST || r == REASON_SOFT_WDT_RST) ? "crash"
       : r == REASON_SOFT_RESTART ? "soft" : "other";
#elif defined(ZAP_PICO)
  RP2040::resetReason_t r = rp2040.getResetReason();
  powerOn = r == RP2040::PWRON_RESET || r == RP2040::RUN_PIN_RESET || r == RP2040::BROWNOUT_RESET;
  return powerOn ? "power" : r == RP2040::WDT_RESET ? "soft" : r == RP2040::SOFT_RESET ? "soft" : "other";
#else
  esp_reset_reason_t r = esp_reset_reason();
  powerOn = r == ESP_RST_POWERON || r == ESP_RST_BROWNOUT;
  return (r == ESP_RST_POWERON || r == ESP_RST_BROWNOUT || r == ESP_RST_EXT) ? "power"
       : (r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT) ? "crash"
       : r == ESP_RST_SW ? "soft" : "other";
#endif
}

inline void zapRestart() {
#if defined(ZAP_PICO)
  rp2040.reboot();
#else
  ESP.restart();
#endif
}

// unique chip number (the app uses it to spot one board in several Free accounts)
inline String zapChipId() {
  char s[24];
#if defined(ZAP_ESP8266)
  snprintf(s, sizeof s, "%08x", (unsigned)ESP.getChipId());
#elif defined(ZAP_PICO)
  pico_get_unique_board_id_string(s, sizeof s);
#else
  uint64_t m = ESP.getEfuseMac();
  snprintf(s, sizeof s, "%04x%08x", (unsigned)(m >> 32), (unsigned)m);
#endif
  return String(s);
}

inline uint32_t zapRandom() {
#if defined(ZAP_ESP8266)
  return RANDOM_REG32 ^ micros();
#elif defined(ZAP_PICO)
  return rp2040.hwrand32();
#else
  return esp_random();
#endif
}

inline void zapAutoReconnect(bool on) {
#if defined(ZAP_PICO)
  (void)on;                                    // Pico W: Zapnode's own WiFi loop reconnects
#else
  WiFi.setAutoReconnect(on);
#endif
}

inline void zapSetHostname(const char* name) {
#if defined(ZAP_ESP8266)
  WiFi.hostname(name);
#else
  WiFi.setHostname(name);
#endif
}

}  // namespace zapnode_impl

// ---------- helpers for your own sketch ----------
inline uint32_t zapFreeHeap() {                 // free RAM in bytes, on every board family
#if defined(ZAP_PICO)
  return rp2040.getFreeHeap();
#else
  return ESP.getFreeHeap();
#endif
}

// Safe example pins per board (the examples use these; in your own sketch use any free pin).
// ZAP_PIN_RELAY1/2 = digital outputs, ZAP_PIN_ANALOG = analog input, ZAP_PIN_PWM = LED / PWM output,
// ZAP_ANALOG_MAX = highest analogRead() value.
#if defined(ZAP_ESP8266)                                     // NodeMCU / Wemos D1 mini
  #define ZAP_PIN_RELAY1 5                                   // D1
  #define ZAP_PIN_RELAY2 4                                   // D2
  #define ZAP_PIN_ANALOG A0
  #define ZAP_PIN_PWM    14                                  // D5
  #define ZAP_ANALOG_MAX 1023
#elif defined(ZAP_PICO)                                      // Raspberry Pi Pico W / Pico 2 W
  #define ZAP_PIN_RELAY1 16
  #define ZAP_PIN_RELAY2 17
  #define ZAP_PIN_ANALOG 26                                  // ADC0
  #define ZAP_PIN_PWM    15
  #define ZAP_ANALOG_MAX 1023
#elif defined(CONFIG_IDF_TARGET_ESP32S2) || defined(CONFIG_IDF_TARGET_ESP32S3)
  #define ZAP_PIN_RELAY1 4
  #define ZAP_PIN_RELAY2 5
  #define ZAP_PIN_ANALOG 1                                   // ADC1
  #define ZAP_PIN_PWM    6
  #define ZAP_ANALOG_MAX 4095
#elif defined(CONFIG_IDF_TARGET_ESP32C3)
  #define ZAP_PIN_RELAY1 4
  #define ZAP_PIN_RELAY2 5
  #define ZAP_PIN_ANALOG 3                                   // ADC1
  #define ZAP_PIN_PWM    6
  #define ZAP_ANALOG_MAX 4095
#elif defined(CONFIG_IDF_TARGET_ESP32C6)
  #define ZAP_PIN_RELAY1 18
  #define ZAP_PIN_RELAY2 19
  #define ZAP_PIN_ANALOG 2                                   // ADC1
  #define ZAP_PIN_PWM    20
  #define ZAP_ANALOG_MAX 4095
#else                                                        // classic ESP32 DevKit
  #define ZAP_PIN_RELAY1 26
  #define ZAP_PIN_RELAY2 27
  #define ZAP_PIN_ANALOG 34
  #define ZAP_PIN_PWM    25
  #define ZAP_ANALOG_MAX 4095
#endif
