# Zapnode library 1.2.0

Connect your IoT board to the Zapnode app in a few lines: switches, sliders, sensor graphs, alerts.

## Boards

| Family | Boards | Board package (Arduino IDE > Boards Manager) |
|---|---|---|
| ESP32 | ESP32 DevKit, ESP32-S2, ESP32-S3, ESP32-C3, ESP32-C6 | "esp32" by Espressif (2.x or newer) |
| ESP8266 | NodeMCU, Wemos D1 mini, ESP-01 / ESP-01S, ESP-12 | "esp8266" by ESP8266 Community |
| Raspberry Pi Pico W | Pico W, Pico 2 W | "Raspberry Pi Pico/RP2040/RP2350" by Earle F. Philhower |

Internet link: WiFi on every board above. ESP32 boards can also use a **SIM modem** or an **Ethernet cable** (see below).

Pico W: add `https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json`
to File > Preferences > Additional boards manager URLs first. For code updates from the app pick
Tools > Flash Size > "2MB (Sketch: 1MB, FS: 1MB)".

**Tested on real boards:** ESP32 DevKit (WiFi) and LilyGO T-Call (ESP32 + SIM800L). The other boards compile, and we are still testing them.

## Getting started (about 15 minutes)

The same steps with common errors and fixes: **[Your first board in 15 minutes](https://zapnode.app/docs/first-board/)**.

1. Arduino IDE 2, **Boards Manager**: install the board package (table above). For an ESP32 that is "esp32" by Espressif Systems.
2. **Library Manager**: install **Zapnode**. When it asks about dependencies, press **Install all** (it needs PubSubClient).
3. In the app ([app.zapnode.app](https://app.zapnode.app)): **+ Add device** > Other IoT device > **Add and make key**. Type your WiFi and press **Download secrets.h**. Your ID, key, server and certificate are already in the file.
4. **File > Examples > Zapnode > 00_BoardTest** (no wiring, checks everything), then **File > Save As** in your own folder. Copy your `secrets.h` over the example's own `secrets.h` and open the sketch again.
5. Connect the board with a USB data cable, pick Tools > Board and Tools > Port, and press **Upload**. No port? Install the driver for the board's USB chip (CH340 or CP210x).
6. The Serial Monitor (115200 baud) shows `connected (rolling code)` and the device shows **Online** in the app. Open it and press **Make from values** to get your first switch. Next: 01_Relays.

The examples use safe pins for each board (`ZAP_PIN_RELAY1`, `ZAP_PIN_RELAY2`, `ZAP_PIN_ANALOG`, `ZAP_PIN_PWM`);
the pin list for every board is at the top of each example. In your own sketch use any free pin.
**ESP32-C3 and ESP32-C6** (and big sketches on any 4 MB ESP32, for example with Bluetooth): pick Tools > Partition Scheme >
"Minimal SPIFFS (1.9MB APP with OTA)". With the esp32 core 4.x the default partition (1.25 MB) is too small for the C3.

## Your code

```cpp
Zapnode.onCommand("FAN", [](bool on) { ... });     // app sends FAN ON / FAN OFF
Zapnode.onValue("SPEED", [](int v) { ... });       // app sends SPEED 128
Zapnode.onText([](const String& c) -> String { ... return "done"; });   // anything else
Zapnode.send("temp", 24.5);                        // reading for value, gauge, graph (key "temp")
Zapnode.setState("FAN", true);                     // tell the app the real state (key "fan")
Zapnode.every(5000, [] { ... });                   // every 5 s, no delay() (best in setup())
Zapnode.activeLow(26);                             // relay module ON with LOW: PIN 26 ON = LOW
Zapnode.setTime(rtcUtcSeconds);                    // optional clock module (RTC) for timers, see below
Zapnode.startOff(26);                              // stays OFF after a power cut (heater, pump, motor)
Zapnode.sendLocation(lat, lon, kmh, course, sats); // GPS tracker position for the app's map
Zapnode.run();                                     // in loop(), always
zapFreeHeap();                                     // free RAM in bytes, on every board
```

Built in, no code needed: encrypted connection (TLS 8883), rolling login code, code update from the app (OTA),
2 saved WiFi + setup hotspot `ESP-Setup-<ID>` (power ON/OFF 5 times quickly to open it),
PIN commands (`PIN 5 ON`, `PIN 5 PWM 128`, `PIN 34 READ`), WATCH pins, AUTO rules that run on the board,
RESTART, WIFI commands, state every 30 s, and the offline reason (power cut, router off, internet down).
The board waits up to 60 s for the internet clock before it logs in, so it uses the rolling code
(if the clock comes later, it logs in again with the rolling code by itself).

## Local control (no internet needed)

When the internet or the server is down, the board still works:

- **Same WiFi:** open `http://<board IP>/` or `http://<ID>.local/` on a phone or laptop on the same WiFi. Log in with the setup code. You get the board's switches, number boxes, pins in use, readings and a command box. Type `LOCAL` in the Serial Monitor or app console to see the address.
- **Bluetooth (ESP32, S3, C3, C6; not S2, ESP8266 or Pico W; still being tested):** write `#define ZAPNODE_BLE` above `#include <Zapnode.h>`, install **NimBLE-Arduino** (2.x) and pick Partition Scheme "Minimal SPIFFS (1.9MB APP with OTA)". The board shows up as `Zapnode-<ID>`.
- Timers set in the app, WATCH pins and AUTO rules keep running on the board with no internet (timers need the clock, see below).
- Changes made offline are told to the app when the server is back.

Code updates (OTA) and WiFi changes are refused locally. Turn local control off with `Zapnode.setLocal(false)`, or give it its own code with `Zapnode.setLocal(true, "your-code")`. Full guide: `LOCAL-CONTROL.md`. Example: `04_LocalControl`.

Rules: include `Zapnode.h` in your main .ino only; never use long `delay()` in `loop()`; keep `secrets.h` private.

## Timers that run on the board

Set a timer on a switch in the app (start, stop, days). The server sends it to the board, the board keeps it in flash
and runs it from its own clock. So the timer keeps working when the internet, the router's internet or the server is down.
No code is needed: it uses the switch's own ON / OFF commands (`PIN 26 ON`, `FAN ON` ...).

- Up to 8 timers per board. The app shows "saved on device" when the board has the same timers as the app.
- The clock comes from the internet (NTP) and the owner's time zone from the app.
- Board off or restarted inside a timer's ON time (06:00-07:00, back at 06:20): it switches ON again as soon as it has the clock, and OFF at 07:00. A timer made while the board was off does the same when it arrives.
- `SCHED` in the app console or Serial Monitor shows the timers, the clock, the last and the next run. `SCHED CLEAR` deletes them on the board.

**After a power cut** each switch comes back as it was (the board keeps its last ON/OFF in flash). When the clock is set,
a timer that started or stopped while the board was off is applied. The newest one wins: if you switched it by hand after
the timer, your choice stays; if the timer started or stopped after your change, the timer wins.
Example: timer 21:55-22:10, power back at 22:00 = ON now, OFF at 22:10. A heater, pump or motor that must never come
back ON by itself: `Zapnode.startOff(pin)` or `Zapnode.startOff("PUMP")` (it waits for the next command or timer start).

**Power cut and no internet:** after a power cut the board has no time until the internet is back, so timers wait.
If your device must keep time without internet, add a clock module (RTC, for example DS3231) and give the board its time
with `Zapnode.setTime()` in `setup()`. `Zapnode.utcTime()` gives the internet time back to set your RTC. Example: `05_ClockModule`.

**A timer did not run?** Send `SCHED`:
- Version different from the app, or the app says "waits for device": the timers did not reach the board (server / connection).
- Clock NOT set: no internet time since power ON and no RTC.
- "last run" shows the timer at the right time, but nothing switched: wiring or hardware.
- It ran, but the wrong thing happened: the switch's command or your code.

## SIM modem instead of WiFi (1.2.0)

For places with no WiFi: vehicles, farms, pumps. Works with the modems that the library **TinyGSM** supports
(SIM800L, SIM7600, A7670, SIM7000 and more) on an ESP32. Install **TinyGSM** (by Volodymyr Shymanskyy) and
**ESP_SSLClient** (by Mobizt) from the Library Manager. Examples `07_SimRelay` and `09_SimGpsTracker` are ready for the
LilyGO T-Call (ESP32 + SIM800L); `07_SimRelay` is tested on a real T-Call.

```cpp
#define TINY_GSM_MODEM_SIM800        // your modem
#define ZAPNODE_SIM
#include <TinyGsmClient.h>
#include <ESP_SSLClient.h>
#include <Zapnode.h>
TinyGsm modem(Serial1);
TinyGsmClient gsm(modem);
// setup(): start the modem (power pins, Serial1.begin, modem.restart()), then
Zapnode.useSim(modem, gsm, "your.apn");    // instead of setWiFi
```

- The connection is encrypted on the ESP32 itself, so even a 2G SIM800L uses the secure port 8883.
- The board clock comes from the mobile network (timers and the rolling code need it).
- If the mobile network or the data link drops, the board tries again every 10 s for the first 2 minutes, then every 30 s. After a power cut it is usually back online within a minute.
- The state is sent every 5 minutes and on every change, to save data: about 1-2 MB a day for a simple board.
- No local page on SIM (phones nearby cannot reach a SIM address). Bluetooth control still works with `ZAPNODE_BLE`.
- Pick Tools > Partition Scheme > "Minimal SPIFFS (1.9MB APP with OTA)".
- Power: SIM modems draw up to 2 A in short bursts. A weak supply makes the modem restart again and again.

## Ethernet instead of WiFi (1.2.0)

ESP32 boards with a network cable: WT32-ETH01 and other LAN8720 boards, or an ESP32 / S3 / C3 with a W5500 module
(esp32 board package 3.0 or newer). Start the cable in `setup()` and call `Zapnode.useEthernet(ETH)` before `begin()`;
everything else works as on WiFi (encryption, internet clock, local page). Example `08_Ethernet`.
Pick Tools > Partition Scheme > "Minimal SPIFFS (1.9MB APP with OTA)": the Ethernet sketch is too big for the default 1.25 MB.

## Limits (server)

The server keeps at most 100 values per board (8 KB state), text values up to 200 characters, value names of 1-24
letters, numbers, `_ . -`, groups up to 16 values, lists up to 64 items, and 30 events per hour.
The library helps: longer text is cut to 200 characters, a bad value name is not sent (warning on Serial),
and NaN / inf (a sensor that did not answer) is sent as `null`.

## What changed in 1.2.0

- SIM modems on ESP32: `Zapnode.useSim()` with TinyGSM (SIM800L, SIM7600, A7670 ...), encrypted on the board, clock from the mobile network, state every 5 min, reconnect every 10 s for the first 2 min. Examples `07_SimRelay`, `09_SimGpsTracker`.
- Ethernet on ESP32: `Zapnode.useEthernet(ETH)` (WT32-ETH01, LAN8720, W5500). Example `08_Ethernet`.
- The app sees the link in the state (`"link":"SIM"` or `"Ethernet"`); STATUS shows the link and its signal.

## What changed in 1.1.2

- After a power cut: switches come back as they were, then the timers that ran while the board was off are applied (newest wins). `Zapnode.startOff()` for loads that must stay OFF.
- Changes made with no server (timers, local page, Bluetooth, power-up) are sent later with their time and source, e.g. `06:00 GPIO 26 ON (timer)`.
- GPS trackers: `Zapnode.sendLocation()` and example `06_GpsTracker` (ESP32 + NEO-6M).

## What changed in 1.1.1

- A timer that reaches the board late (board was off or offline at its start time) switches ON at once if it is inside its ON time.
- The same timers sent again by the server change nothing. Serial shows after a restart whether a timer was switched ON again.

## What changed in 1.1.0

- Timers from the app run on the board, also with no internet (see above). `SCHED`, `SCHED CLEAR`. New: `Zapnode.setTime()`, `Zapnode.utcTime()`, example `05_ClockModule`.
- The app's pin switch (`p26`) shows the real pin, also when your own command (`FAN ON`) switched it. `activeLow` pins are shown from the start.
- The board tells the app its own commands (`cmds`: `FAN ON`, `FAN OFF`, `SPEED <n>`), for the app's command list.
- Limits checks: text cut to 200 characters, NaN as null, value name warning. Serial Monitor commands up to 1000 characters.

## What changed in 1.0.2

- `Zapnode.activeLow(26);` in setup() for relay modules that switch ON with LOW: the app's `PIN 26 ON` then really switches the relay ON, no "reversed" tick needed. The pin starts OFF.

## What changed in 1.0.1

- Server name is now mqtt.zapnode.app (own domain) in the library and every example.

## What changed in 1.0

- New boards: ESP32-S2, ESP32-S3, ESP32-C3, ESP32-C6 (own pin checks per chip) and Raspberry Pi Pico W.
- Steadier connection: keepalive 60 s (no more reconnects on slow networks).
- Clock: waits for the internet clock, asks again every 30 s, and switches from the plain key to the rolling code by itself.
- The board tells the app its chip number and board family.

License: MIT.
