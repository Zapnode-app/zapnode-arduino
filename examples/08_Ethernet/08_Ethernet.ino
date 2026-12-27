// 08_Ethernet: two relays switched from the Zapnode app over a network cable (no WiFi).
// Boards: WT32-ETH01 (or any ESP32 with a LAN8720 chip), or an ESP32 / S3 / C3 + W5500 module.
// Needs the esp32 board package 3.0 or newer. Everything works as on WiFi: encryption, clock, local page.
// Wiring:
//   WT32-ETH01: relay IN1 -> IO4, IN2 -> IO14 (the Ethernet chip uses IO0, 16, 18, 19, 21, 22, 23, 25, 26, 27).
//   W5500 module: SCK, MISO, MOSI, CS, INT, RST to the pins below; relays to ZAP_PIN_RELAY1 / ZAP_PIN_RELAY2.
// App (Customize): two Switch widgets. Fan: "FAN ON" / "FAN OFF", key "fan". Light: "LIGHT ON" / "LIGHT OFF", key "light".
// ESP32-C3 / C6: Tools > Partition Scheme > "Minimal SPIFFS (1.9MB APP with OTA)" (the default is too small there).
#include <Zapnode.h>
#include <ETH.h>
#include <SPI.h>
#include "secrets.h"

#if !defined(ESP32) || !defined(ESP_ARDUINO_VERSION_MAJOR) || ESP_ARDUINO_VERSION_MAJOR < 3
  #error "This example needs an ESP32 with the esp32 board package 3.0 or newer"
#endif

#if defined(CONFIG_IDF_TARGET_ESP32)
  #define USE_W5500 0                // classic ESP32: 0 = WT32-ETH01 / LAN8720, 1 = W5500 module
#else
  #define USE_W5500 1                // S3 / C3 / C6 have no LAN8720 port: W5500 module
#endif

#if USE_W5500
  const int W5500_SCK = 18, W5500_MISO = 19, W5500_MOSI = 23, W5500_CS = 5, W5500_INT = 4, W5500_RST = -1;   // change to your wiring
  const int FAN_PIN = ZAP_PIN_RELAY1, LIGHT_PIN = ZAP_PIN_RELAY2;
#else
  const int FAN_PIN = 4, LIGHT_PIN = 14;
#endif
const int RELAY_ON_LEVEL = LOW;

void relay(int pin, bool on) { digitalWrite(pin, on ? RELAY_ON_LEVEL : !RELAY_ON_LEVEL); }

void setup() {
  Serial.begin(115200);
  pinMode(FAN_PIN, OUTPUT);   relay(FAN_PIN, false);
  pinMode(LIGHT_PIN, OUTPUT); relay(LIGHT_PIN, false);
  if (RELAY_ON_LEVEL == LOW) { Zapnode.activeLow(FAN_PIN); Zapnode.activeLow(LIGHT_PIN); }
#if USE_W5500
  SPI.begin(W5500_SCK, W5500_MISO, W5500_MOSI);
  ETH.begin(ETH_PHY_W5500, 1, W5500_CS, W5500_INT, W5500_RST, SPI);
#else
  ETH.begin(ETH_PHY_LAN8720, 1, 23, 18, 16, ETH_CLOCK_GPIO0_IN);   // WT32-ETH01: address 1, MDC 23, MDIO 18, power 16
#endif
  Zapnode.useEthernet(ETH);
  Zapnode.setLocal(true, SETUP_CODE);   // local page login on the cable network
  Zapnode.setServer(ZAP_HOST, ZAP_CA);
  Zapnode.onCommand("FAN",   [](bool on) { relay(FAN_PIN, on); });
  Zapnode.onCommand("LIGHT", [](bool on) { relay(LIGHT_PIN, on); });
  Zapnode.begin(ZAP_ID, ZAP_KEY);
  Zapnode.setState("FAN", false);
  Zapnode.setState("LIGHT", false);
}

void loop() {
  Zapnode.run();
}
