// 00_BoardTest: checks the Zapnode library on a bare board (ESP32 family, ESP8266, Pico W). No wiring needed.
// Open Serial Monitor at 115200. Each step prints "TEST ... PASS" when it works.
//
// App (Customize) for this device:
//   Switch  "Lamp"    ON "LAMP ON", OFF "LAMP OFF", key "lamp"      -> built-in LED
//   Slider  "Level"   min 0, max 100, command "LEVEL {v}", key "level"
//   Value   "Uptime"  key "uptime", unit "s"     (every 5 s)
//   Value   "Free RAM" key "heap", unit "KB"     (every 5 s, same period as uptime: both must change)
//   Value   "WiFi"    key "rssi", unit "dBm"     (every 10 s)
//   Value   "Status"  key "status"               (text)
// Commands to type in the app console: PING, HELLO, STATUS, LED ON, LED OFF, PIN 2 READ, RESTART.
// ESP32-C3 / C6: Tools > Partition Scheme > "Minimal SPIFFS (1.9MB APP with OTA)" (the default is too small there).
#include <Zapnode.h>
#include "secrets.h"

const int LAMP_PIN = zapnode_impl::LED_PIN;          // the board's built-in LED (some ESP32 boards have none:
const int LAMP_ON  = zapnode_impl::LED_ON_LEVEL;     //   nothing lights, the test still runs)

int level = 0;
bool wasOnline = false;
unsigned long onlineAt = 0;

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println("=== Zapnode board test, library " ZAPNODE_LIB_VERSION " ===");
  Serial.println("Board: " ZAP_FAMILY);
  pinMode(LAMP_PIN, OUTPUT);
  digitalWrite(LAMP_PIN, !LAMP_ON);

  Zapnode.setWiFi(WIFI_NAME, WIFI_PASS, SETUP_CODE);
  Zapnode.setServer(ZAP_HOST, ZAP_CA);
  Zapnode.setVersion("boardtest-" ZAPNODE_LIB_VERSION);

  Zapnode.onCommand("LAMP", [](bool on) {
    digitalWrite(LAMP_PIN, on ? LAMP_ON : !LAMP_ON);
    Serial.printf("TEST onCommand PASS: LAMP %s\n", on ? "ON" : "OFF");
  });
  Zapnode.onValue("LEVEL", [](int v) {
    level = constrain(v, 0, 100);
    Serial.printf("TEST onValue PASS: LEVEL %d\n", level);
  });
  Zapnode.onText([](const String& c) -> String {      // commands arrive in CAPITALS
    if (c == "PING")  { Serial.println("TEST onText PASS: PING"); return "PONG"; }
    if (c == "HELLO") return "Hello from " + String(ZAP_ID) + ", level " + String(level);
    return "";                                       // not ours: the app shows "Unknown"
  });

  // two timers with the same period (fixed in 0.2: both must run) + one slower timer
  Zapnode.every(5000,  [] { Zapnode.send("uptime", (int)(millis() / 1000)); });
  Zapnode.every(5000,  [] { Zapnode.send("heap", (int)(zapFreeHeap() / 1024)); });
  Zapnode.every(10000, [] { Zapnode.send("rssi", (int)WiFi.RSSI()); });

  Zapnode.begin(ZAP_ID, ZAP_KEY);
  Zapnode.setState("LAMP", false);
  Zapnode.send("status", "Board test running");
  Serial.println("TEST begin PASS: now waiting for WiFi and the server");
}

void loop() {
  Zapnode.run();

  static bool wifiShown = false;
  if (!wifiShown && WiFi.status() == WL_CONNECTED) {
    wifiShown = true;
    Serial.printf("TEST WiFi PASS: %s, IP %s, %d dBm\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(), (int)WiFi.RSSI());
  }
  bool online = Zapnode.connected();
  if (online && !wasOnline) {
    onlineAt = millis();
    Serial.printf("TEST server PASS: online after %lu s (check the app: device shows Online)\n", millis() / 1000);
  }
  if (!online && wasOnline) Serial.println("NOTE server connection lost, the library reconnects by itself");
  wasOnline = online;
}
