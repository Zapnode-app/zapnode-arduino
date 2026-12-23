# Zapnode local control (no internet needed)

Library 0.3 and later. Your board keeps working when the home internet or the Zapnode server is down.

| Way | Needs | Boards | Works when |
|---|---|---|---|
| Local page | Phone and board on the same WiFi router | All (ESP32 family, ESP8266, Pico W) | Internet or server is down, router is on |
| Bluetooth LE | `#define ZAPNODE_BLE` + NimBLE-Arduino library | ESP32, ESP32-S3, C3, C6 (not S2, ESP8266 or Pico W) | No router at all |
| Rules on the board | Nothing extra | All | Always (WATCH, AUTO, your own code) |

## 1. Local page on the same WiFi

Nothing to add. It is on by default.

1. Upload your sketch and open the Serial Monitor (115200). After the board joins WiFi it prints:
   `Local control: http://192.168.1.23/ or http://my-device.local/`
   You can also type `LOCAL` in the Serial Monitor or in the app console.
2. On a phone on the same WiFi, open that address. (Android often does not resolve `.local` names: use the IP. Set a fixed IP for the board in your router so it does not change.)
3. Enter the setup code (the `SETUP_CODE` you gave `Zapnode.setWiFi`). It must be 8-63 characters.
4. The page shows:
   - a button for every `onCommand` (ON/OFF) and a number box for every `onValue`,
   - pins switched from the app (`PIN n ...`),
   - your readings (`Zapnode.send`),
   - a command box for any command (`STATUS`, `PIN 5 ON`, your own words).
   It refreshes every 3 seconds and shows if the server is reachable.

Security:
- The code is never sent in plain text by the page: the board sends a one-time number and the page answers with an HMAC-SHA256 of it.
- After login the page gets a token for 12 hours (up to 4 phones).
- 5 wrong codes lock local login for 5 minutes.
- Code updates (OTA) and WiFi changes are refused locally; use the app or USB serial.
- Traffic on your WiFi is not encrypted (plain HTTP). Use a WPA2 or WPA3 password on your WiFi.

## 2. Bluetooth LE (ESP32 boards)

1. Library Manager: install **NimBLE-Arduino** (version 2.x).
2. In your sketch, above the include:
   ```cpp
   #define ZAPNODE_BLE
   #include <Zapnode.h>
   ```
3. Tools > Partition Scheme > **Minimal SPIFFS (1.9MB APP with OTA)** (Bluetooth needs about 200 KB more flash).
4. Upload. Serial Monitor shows `Bluetooth ON: Zapnode-<ID>`.
5. Connect from the Zapnode app (Bluetooth button, in the Play Store app) or any Bluetooth LE UART tool, send `HELLO`, then log in with the same setup code.

Protocol (Nordic UART service `6E400001-B5A3-F393-E0A9-E50E24DCCA9E`, lines end with `\n`):

| Phone sends | Board answers |
|---|---|
| `HELLO` | `N <one-time number>` and `I {"zapnode","id","fw","ble"}` |
| `LOGIN <hex HMAC-SHA256(code, "zap-local-v1:" + number)>` | `OK LOGIN`, then `U {...}` and `S {...}`; or `ERR <reason>` |
| `LOGIN <code>` (test tools only) | same |
| `STATE` / `UI` | `S {"server":..,"state":{..}}` / `U {"cmds":[..]}` |
| any command, e.g. `FAN ON` | `R <reply>` then `S {...}` |

While logged in, the board also sends `S {...}` every 5 seconds.

## 3. Local API (for apps)

All answers allow calls from other origins (CORS), so the Zapnode phone app can use them.

| Call | Fields | Answer |
|---|---|---|
| `GET /api/info` | none | `{"zapnode":"0.3","id":"my-device","fw":"...","ble":true}` |
| `GET /api/nonce` | none | one-time number, valid 60 s |
| `POST /api/login` | `n`, `h` (or `c` = code, test tools) | `{"ok":true,"t":"<token>"}` or `{"ok":false,"e":"..."}` |
| `POST /api/ui` | `t` | `{"cmds":[{"n":"FAN","t":"switch","k":"fan"}]}` |
| `POST /api/state` | `t` | `{"server":false,"state":{...}}` |
| `POST /api/cmd` | `t`, `c` | reply text |
| `POST /api/logout` | `t` | `OK` |

The board's state (sent to the server) now carries `net.ip` and `net.local`, so the app can show the local address.

## 4. Settings

```cpp
Zapnode.setLocal(false);                     // no local page, no Bluetooth
Zapnode.setLocal(true, "my-local-code-123"); // a different code for local control (8-63 characters)
```
Call it before `Zapnode.begin()`.

## 5. When the internet is down

- The board tries the server less often (up to once a minute), so the local page stays fast.
- Changes you make locally are kept and the app gets one note when the server is back:
  `Changed on the board while the server was not reachable: FAN is ON; ...`
