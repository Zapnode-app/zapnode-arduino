// 07_SimRelay: two relays switched from the Zapnode app over a SIM card (no WiFi needed).
// Board: ESP32 + SIM modem. Ready for the LilyGO T-Call (ESP32 + SIM800L); for another board set the pins below.
// Libraries (Library Manager): "TinyGSM" by Volodymyr Shymanskyy, "ESP_SSLClient" by Mobizt.
// The connection is encrypted on the ESP32 itself, so a 2G SIM800L also uses the secure port 8883.
// Other modems: change TINY_GSM_MODEM_SIM800 to TINY_GSM_MODEM_SIM7600, TINY_GSM_MODEM_A7672X, TINY_GSM_MODEM_SIM7000 ...
// Power: SIM modems take up to 2 A in short bursts. Use a good 5 V 2 A supply or a charged battery, not a laptop USB port.
// Keep the antenna connected whenever the board has power: a SIM modem sends up to 2 W and can damage itself without it.
// Data: about 1-2 MB a day with the state every 5 min (more if your values change often).
// Wiring: relay IN1 -> GPIO 32, IN2 -> GPIO 33 (free on the T-Call; GPIO 26/27 talk to the modem there).
// App (Customize): two Switch widgets. Fan: "FAN ON" / "FAN OFF", key "fan". Light: "LIGHT ON" / "LIGHT OFF", key "light".
// Tools > Partition Scheme > "Minimal SPIFFS (1.9MB APP with OTA)" (the sketch is bigger than the default 1.2 MB).
// Tested on a T-Call v1.3 (board "ESP32 Wrover Module"). Upload stops with "Wrong boot mode"? Try again, or hold IO0 to GND while it says "Connecting...".
#define TINY_GSM_MODEM_SIM800        // your modem (see the list above)
#define ZAPNODE_SIM                  // Zapnode over the SIM modem instead of WiFi
#include <TinyGsmClient.h>
#include <ESP_SSLClient.h>
#include <Zapnode.h>
#include <Wire.h>
#include "secrets.h"

#if !defined(ESP32)
  #error "This example is for ESP32 boards"
#endif

// LilyGO T-Call SIM800L pins. Other ESP32 + SIM800L module: MODEM_RX 16, MODEM_TX 17 and -1 for the pins you don't have.
const int MODEM_RX = 26, MODEM_TX = 27;      // ESP32 receives on MODEM_RX (modem TX goes here)
const int MODEM_PWKEY = 4, MODEM_RST = 5, MODEM_POWER_ON = 23;
const bool TCALL_POWER_CHIP = true;          // T-Call: keep its battery chip (IP5306) on; false for other boards

const int FAN_PIN = 32, LIGHT_PIN = 33;
const int RELAY_ON_LEVEL = LOW;              // most relay modules switch ON with LOW

HardwareSerial& SerialAT = Serial1;
TinyGsm modem(SerialAT);
TinyGsmClient gsm(modem);

void relay(int pin, bool on) { digitalWrite(pin, on ? RELAY_ON_LEVEL : !RELAY_ON_LEVEL); }
void outPin(int pin, int level) { if (pin >= 0) { pinMode(pin, OUTPUT); digitalWrite(pin, level); } }

void startModem() {
  if (TCALL_POWER_CHIP) {                    // IP5306: stay on when running from the battery
    Wire.begin(21, 22);
    Wire.beginTransmission(0x75); Wire.write(0x00); Wire.write(0x37); Wire.endTransmission();
  }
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
  pinMode(FAN_PIN, OUTPUT);   relay(FAN_PIN, false);
  pinMode(LIGHT_PIN, OUTPUT); relay(LIGHT_PIN, false);
  if (RELAY_ON_LEVEL == LOW) { Zapnode.activeLow(FAN_PIN); Zapnode.activeLow(LIGHT_PIN); }
  startModem();
  Zapnode.useSim(modem, gsm, SIM_APN, SIM_USER, SIM_PASS);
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
