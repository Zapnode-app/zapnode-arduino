// 05_ClockModule: a clock module (RTC) keeps the app's timers running after a power cut with no internet.
// Timers set in the app run on the board itself. They need the time: normally it comes from the internet.
// After a power cut with no internet the board has no time, so the timers wait. With an RTC module they don't.
//
// Library: "RTClib" by Adafruit (Library Manager). Module: DS3231 (best) or DS1307 (change RTC_DS3231 to RTC_DS1307).
// Wiring (I2C): VCC -> 3V3, GND -> GND, SDA / SCL -> the board's I2C pins:
//   ESP32 DevKit SDA 21 / SCL 22, ESP8266 NodeMCU D2 (GPIO 4) / D1 (GPIO 5), Pico W GP4 / GP5, S2/S3/C3/C6: see your board.
//   (On ESP8266 D1/D2 are also the relay pins of 01_Relays: use other relay pins there.)
// App: a Switch widget with ON "PIN <relay pin> ON", OFF "PIN <relay pin> OFF", and a timer on it.
// The RTC keeps UTC time; the app sends the time zone with the timers.
// ESP32-C3 / C6: Tools > Partition Scheme > "Minimal SPIFFS (1.9MB APP with OTA)" (the default is too small there).
#include <Zapnode.h>
#include <RTClib.h>
#include "secrets.h"

RTC_DS3231 rtc;
bool rtcOk = false;

void setup() {
  Serial.begin(115200);
  Zapnode.activeLow(ZAP_PIN_RELAY1);     // relay module ON with LOW (most are). Remove this line if yours is ON with HIGH.
  rtcOk = rtc.begin();
  if (!rtcOk) Serial.println("No RTC found: check SDA/SCL wiring");
  else if (rtc.lostPower()) Serial.println("RTC has no time yet (new battery?): it gets the internet time soon");
  else Zapnode.setTime(rtc.now().unixtime());   // the board has the time at once, internet or not
  Zapnode.setWiFi(WIFI_NAME, WIFI_PASS, SETUP_CODE);
  Zapnode.setServer(ZAP_HOST, ZAP_CA);
  Zapnode.begin(ZAP_ID, ZAP_KEY);
  // once an hour: put the internet time into the RTC, so it stays right
  Zapnode.every(3600000UL, [] {
    uint32_t t = Zapnode.utcTime();
    if (rtcOk && t && Zapnode.connected()) { rtc.adjust(DateTime(t)); Serial.println("RTC set from internet time"); }
  });
}

void loop() {
  Zapnode.run();
  // first internet time after a start: set the RTC at once (it may have had none)
  static bool done = false;
  if (!done && rtcOk && Zapnode.connected() && Zapnode.utcTime()) {
    rtc.adjust(DateTime(Zapnode.utcTime())); done = true; Serial.println("RTC set from internet time");
  }
}
