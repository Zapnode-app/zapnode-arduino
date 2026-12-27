// ZapnodeLocal.h: local control with no internet. Part of Zapnode.h (it includes this file
// inside its own namespace), do not include it yourself.
//
// 1) Same WiFi (router on, internet not needed): open http://<board IP>/ or http://<ID>.local/
//    in the phone browser. Login = the setup code (Zapnode.setWiFi), or the code given to
//    Zapnode.setLocal(true, "...") . 5 wrong codes = locked for 5 minutes.
//    Local API for apps (all POST, form fields; t = token from /api/login):
//      GET  /api/info                      {"zapnode","id","fw","ble"}  (no login)
//      GET  /api/nonce                     one-time number for the safe login (valid 60 s)
//      POST /api/login   n, h              h = hex HMAC-SHA256(code, "zap-local-v1:" + n)   (or c = code, for test tools)
//                                          -> {"ok":true,"t":"<token>"}   token valid 12 hours, up to 4 phones
//      POST /api/ui      t                 {"cmds":[{"n":"FAN","t":"switch","k":"fan"},...]}
//      POST /api/state   t                 {"server":true|false,"state":{ same as the app state }}
//      POST /api/cmd     t, c              runs the command (same words as the app), answers the reply text
//      POST /api/logout  t
// 2) Bluetooth LE (ESP32, ESP32-S3/C3/C6 with #define ZAPNODE_BLE): name "Zapnode-<ID>",
//    Nordic UART service. Lines end with "\n". Phone -> board: HELLO, LOGIN <hex HMAC or code>,
//    STATE, UI, or any command. Board -> phone: "N <nonce>", "I {info}", "OK LOGIN", "ERR <why>",
//    "R <reply>", "S {state}" (also every 5 s while logged in), "U {ui}".
// Code update (OTA) and WiFi changes are refused here: only from the app or USB serial.
// Changes made while the server is not reachable are told to the app when it is back.

const char* localCode = nullptr;              // nullptr = the setup code
const char* lcode() { return localCode && *localCode ? localCode : SETUP_CODE; }
struct LocalToken { char t[33]; unsigned long until; };
LocalToken ltok[4];
char lnonce[17] = ""; unsigned long lnonceAt = 0;
uint8_t lfails = 0; unsigned long llockUntil = 0;
bool mdnsOn = false;
const unsigned long TOKEN_MS = 12UL * 3600UL * 1000UL;

uint32_t rnd32() { return zapRandom(); }
void randHex(char* out, int bytes) { for (int i = 0; i < bytes; i++) snprintf(out + i * 2, 3, "%02x", (unsigned)(rnd32() & 255)); }
void newNonce(char* n) { randHex(n, 8); }

bool sameText(const String& a, const String& b) {            // same time for right and wrong codes
  if (a.length() != b.length()) return false;
  uint8_t d = 0; for (unsigned i = 0; i < a.length(); i++) d |= a[i] ^ b[i];
  return d == 0;
}

// "" = OK, else the reason. hmacHex = answer to nonce; or plain = the code itself (test tools)
String checkLogin(const String& hmacHex, const char* nonce, const String& plain) {
  if (strlen(lcode()) < 8) return "Local control needs a setup code of 8-63 characters on the board";
  if (llockUntil && (long)(millis() - llockUntil) < 0) return "Too many wrong codes. Try again in a few minutes";
  bool ok = false;
  if (hmacHex.length() == 64 && nonce[0]) {
    String msg = String("zap-local-v1:") + nonce;
    uint8_t mac[32]; char hex[65];
    otpHmac((const uint8_t*)lcode(), strlen(lcode()), (const uint8_t*)msg.c_str(), msg.length(), mac);
    for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", mac[i]);
    String h = hmacHex; h.toLowerCase();
    ok = sameText(h, String(hex));
  } else if (plain.length()) ok = sameText(plain, String(lcode()));
  if (ok) { lfails = 0; return ""; }
  if (++lfails >= 5) { lfails = 0; llockUntil = millis() + 5UL * 60UL * 1000UL; return "Too many wrong codes. Locked for 5 minutes"; }
  return "Wrong code";
}

String newToken() {
  int slot = 0;
  for (int i = 0; i < 4; i++) {
    if (!ltok[i].t[0] || (long)(millis() - ltok[i].until) >= 0) { slot = i; break; }
    if ((long)(ltok[i].until - ltok[slot].until) < 0) slot = i;       // all in use: replace the oldest
  }
  randHex(ltok[slot].t, 16);
  ltok[slot].until = millis() + TOKEN_MS;
  return String(ltok[slot].t);
}
bool tokenOk(const String& t) {
  if (t.length() != 32) return false;
  for (int i = 0; i < 4; i++) if (ltok[i].t[0] && (long)(millis() - ltok[i].until) < 0 && sameText(t, String(ltok[i].t))) return true;
  return false;
}
void dropToken(const String& t) { for (int i = 0; i < 4; i++) if (t.length() == 32 && sameText(t, String(ltok[i].t))) ltok[i].t[0] = 0; }

// the same command words as the app; the reply text comes back
String runLocal(const String& c, const char* from) {
  String out;
  replyCapture = &out; cmdFrom = from;
  onCommand(c);
  replyCapture = nullptr; cmdFrom = "";
  return out.length() ? out : String("OK");
}

String jsonText(const String& s) { String t = s; t.replace("\\", "\\\\"); t.replace("\"", "\\\""); return "\"" + t + "\""; }
String uiJson() {
  String j = "{\"cmds\":[";
  for (int i = 0; i < nUserCmds; i++) {
    String k = userCmds[i].name; k.toLowerCase();
    if (i) j += ",";
    j += "{\"n\":" + jsonText(userCmds[i].name) + ",\"t\":\"" + (userCmds[i].onOff ? "switch" : "value") + "\",\"k\":" + jsonText(k) + "}";
  }
  return j + "]}";
}
String localState() { return String("{\"server\":") + (mqtt.connected() ? "true" : "false") + ",\"state\":" + stateJson(mqtt.connected()) + "}"; }

#if defined(ZAPNODE_HAS_BLE)
String bleName() { return String("Zapnode-") + MQTT_ID; }
#endif
String infoJson() {
  return String("{\"zapnode\":\"" ZAPNODE_LIB_VERSION "\",\"id\":") + jsonText(MQTT_ID) + ",\"fw\":" + jsonText(fwName) +
#if defined(ZAPNODE_HAS_BLE)
         ",\"ble\":true}";
#else
         ",\"ble\":false}";
#endif
}

String localText() {
  if (!localOn) return "Local control is OFF (Zapnode.setLocal)";
  String s = "Local control: ";
  if (hasLocalPage() && netUp()) s += "http://" + netIp() + "/ or http://" + String(MQTT_ID) + ".local/";
  else s += hasLocalPage() ? String("no ") + linkName() + " now" : String("no local page on SIM");
#if defined(ZAPNODE_HAS_BLE)
  s += ", Bluetooth \"" + bleName() + "\"";
#endif
  if (strlen(lcode()) < 8) s += " (needs a setup code of 8-63 characters)";
  return s;
}

const char LOCAL_PAGE[] PROGMEM = R"HTML(<!doctype html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Zapnode local control</title><style>
body{margin:0;font:15px system-ui,sans-serif;background:#0B1220;color:#E6EDF7}.w{max-width:480px;margin:auto;padding:14px}
h1{font-size:18px;margin:4px 0}h2{font-size:13px;color:#8A98B0;font-weight:600;margin:16px 0 4px;text-transform:uppercase}
.s{color:#8A98B0;font-size:13px}.ok{color:#2EE6A8}.bad{color:#FFB020}
.c{background:#131C2E;border:1px solid #22304A;border-radius:4px;padding:10px 12px;margin:8px 0;display:flex;align-items:center;justify-content:space-between;gap:8px}
button{background:#00D1FF;color:#0B1220;border:0;border-radius:4px;padding:9px 14px;font-weight:600;font-size:14px;min-width:64px}
button.off{background:#22304A;color:#E6EDF7}input{background:#0B1220;color:#E6EDF7;border:1px solid #22304A;border-radius:4px;padding:8px;font-size:14px;width:100%;box-sizing:border-box}
.n{width:90px}.r{white-space:pre-wrap;font-size:13px;color:#8A98B0;min-height:18px}.hide{display:none}
</style></head><body><div class="w">
<h1 id="ti">Zapnode</h1><div class="s" id="st">Loading...</div>
<div id="lg" class="hide"><p>Local control works on this WiFi, even with no internet. Enter the setup code of this device.</p>
<input id="cd" type="password" placeholder="Setup code" autocomplete="current-password"><p><button id="lb">Open</button></p><div class="r" id="le"></div></div>
<div id="mn" class="hide"><div id="ls"></div><h2>Pins</h2><div id="ps"></div><h2>Readings</h2><div id="vs"></div>
<h2>Command</h2><div class="c"><input id="tx" placeholder="e.g. STATUS"><button id="sb">Send</button></div>
<div class="r" id="rp"></div><p><button class="off" id="ob">Log out</button></p></div>
</div><script>
var K=[],H=[];(function(){for(var c=2,n=0;n<64;c++){for(var i=2;i*i<=c;i++)if(c%i==0)break;if(i*i>c){if(n<8)H[n]=Math.pow(c,.5)*4294967296|0;K[n++]=Math.pow(c,1/3)*4294967296|0}}})();
function sha(m){m=m.slice();var l=m.length*8,h=H.slice(),w=[],j,t,a,b;m.push(128);while(m.length%64!=56)m.push(0);for(j=7;j>=0;j--)m.push(j>3?0:l>>>j*8&255);
for(j=0;j<m.length;j+=64){for(t=0;t<64;t++){if(t<16)w[t]=m[j+4*t]<<24|m[j+4*t+1]<<16|m[j+4*t+2]<<8|m[j+4*t+3];else{a=w[t-15];b=w[t-2];w[t]=w[t-16]+((a>>>7|a<<25)^(a>>>18|a<<14)^a>>>3)+w[t-7]+((b>>>17|b<<15)^(b>>>19|b<<13)^b>>>10)|0}}
var A=h[0],B=h[1],C=h[2],D=h[3],E=h[4],F=h[5],G=h[6],I=h[7];for(t=0;t<64;t++){a=I+((E>>>6|E<<26)^(E>>>11|E<<21)^(E>>>25|E<<7))+(E&F^~E&G)+K[t]+w[t]|0;b=((A>>>2|A<<30)^(A>>>13|A<<19)^(A>>>22|A<<10))+(A&B^A&C^B&C)|0;I=G;G=F;F=E;E=D+a|0;D=C;C=B;B=A;A=a+b|0}
h[0]=h[0]+A|0;h[1]=h[1]+B|0;h[2]=h[2]+C|0;h[3]=h[3]+D|0;h[4]=h[4]+E|0;h[5]=h[5]+F|0;h[6]=h[6]+G|0;h[7]=h[7]+I|0}
var o=[];for(j=0;j<32;j++)o.push(h[j>>2]>>>24-8*(j&3)&255);return o}
function by(s){s=unescape(encodeURIComponent(s));var o=[];for(var i=0;i<s.length;i++)o.push(s.charCodeAt(i));return o}
function hmac(k,m){k=by(k);if(k.length>64)k=sha(k);while(k.length<64)k.push(0);var x=k.map(function(v){return v^54}),y=k.map(function(v){return v^92});
return sha(y.concat(sha(x.concat(by(m))))).map(function(v){return(v<16?'0':'')+v.toString(16)}).join('')}
var $=function(i){return document.getElementById(i)},tk=localStorage.zt||'',S={},U={},sk={online:1,fw:1,led:1,rssi:1,net:1};
function show(m){$('lg').className=m?'hide':'';$('mn').className=m?'':'hide'}
function post(u,d){var f=new URLSearchParams(d||{});if(tk)f.append('t',tk);return fetch(u,{method:'POST',body:f}).then(function(r){
if(r.status==401){tk='';localStorage.removeItem('zt');show(0);throw 0}return r.text()})}
function el(t,c,x){var e=document.createElement(t);if(c)e.className=c;if(x!=null)e.textContent=x;return e}
function row(name,right){var d=el('div','c');d.append(el('span','',name));right.forEach(function(r){d.append(r)});return d}
function send(c){if(!c)return;$('rp').textContent='...';post('/api/cmd',{c:c}).then(function(t){$('rp').textContent=t;poll()}).catch(function(){})}
function build(){var l=$('ls');l.textContent='';(U.cmds||[]).forEach(function(c){
if(c.t=='switch'){var b=el('button');b.onclick=function(){send(c.n+(S[c.k]===true?' OFF':' ON'))};U[c.k]=function(v){b.textContent=v===true?'ON':'OFF';b.className=v===true?'':'off'};l.append(row(c.n,[b]))}
else{var i=el('input','n');i.type='number';var b2=el('button','','Set');b2.onclick=function(){send(c.n+' '+i.value)};U[c.k]=function(v){if(document.activeElement!=i&&v!=null)i.value=v};l.append(row(c.n,[i,b2]))}
sk[c.k]=1})}
function draw(j){S=j.state||{};var n=S.net||{};$('st').innerHTML='';$('st').append(el('span',j.server?'ok':'bad',j.server?'Server connected':'Server not reachable (local control still works)'),
document.createTextNode(' · '+(S.fw||'')+(n.ip?' · '+n.ip:'')));for(var k in U)if(typeof U[k]=='function')U[k](S[k]);
var p=$('ps'),v=$('vs');p.textContent='';v.textContent='';for(k in S){var m=/^p(\d+)$/.exec(k);if(m){(function(g,val){var b=el('button',val>0?'':'off',val>1?String(val):val?'ON':'OFF');
b.onclick=function(){send('PIN '+g+(val?' OFF':' ON'))};p.append(row('GPIO '+g,[b]))})(m[1],S[k])}else if(!sk[k])v.append(row(k,[el('b','',typeof S[k]=='object'?JSON.stringify(S[k]):String(S[k]))]))}
if(!p.children.length)p.append(el('div','s','None in use'));if(!v.children.length)v.append(el('div','s','None'))}
function poll(){return post('/api/state').then(function(t){draw(JSON.parse(t))}).catch(function(){})}
function start(){show(1);post('/api/ui').then(function(t){U=JSON.parse(t);build();poll()}).catch(function(){})}
$('lb').onclick=function(){var c=$('cd').value;$('le').textContent='...';fetch('/api/nonce').then(function(r){return r.text()}).then(function(n){
var f=new URLSearchParams();f.append('n',n);f.append('h',hmac(c,'zap-local-v1:'+n));return fetch('/api/login',{method:'POST',body:f})}).then(function(r){return r.json()}).then(function(j){
if(j.ok){tk=j.t;localStorage.zt=tk;$('cd').value='';$('le').textContent='';start()}else $('le').textContent=j.e})};
$('cd').onkeydown=function(e){if(e.key=='Enter')$('lb').click()};$('sb').onclick=function(){send($('tx').value)};$('tx').onkeydown=function(e){if(e.key=='Enter')$('sb').click()};
$('ob').onclick=function(){post('/api/logout').catch(function(){});tk='';localStorage.removeItem('zt');show(0)};
fetch('/api/info').then(function(r){return r.json()}).then(function(i){$('ti').textContent=i.id;document.title=i.id+' - Zapnode local';$('st').textContent=i.fw;if(tk)start();else show(0)});
setInterval(function(){if(tk)poll()},3000);
</script></body></html>
)HTML";

bool localAllowed() {
  if (setupMode || !localOn) { server.send(404, "text/plain", "Not found"); return false; }
  server.sendHeader("Access-Control-Allow-Origin", "*");        // the Zapnode phone app calls these too
  server.sendHeader("Cache-Control", "no-store");
  return true;
}
bool localAuth() {
  if (!localAllowed()) return false;
  if (!tokenOk(server.arg("t"))) { server.send(401, "application/json", "{\"ok\":false,\"e\":\"Please log in\"}"); return false; }
  return true;
}
void localOptions() {                                           // browser check before a call from the app
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
  server.sendHeader("Access-Control-Allow-Private-Network", "true");
  server.send(204);
}

void localPage() { if (localAllowed()) server.send_P(200, "text/html", LOCAL_PAGE); }

#if defined(ZAPNODE_HAS_BLE)
void bleSetup();
void bleLoop();
#endif

void localSetup() {
  const char* paths[] = { "/api/info", "/api/nonce", "/api/login", "/api/ui", "/api/state", "/api/cmd", "/api/logout" };
  if (!hasLocalPage()) {                        // SIM: no local page (phones can't reach a SIM address); Bluetooth still works
#if defined(ZAPNODE_HAS_BLE)
    if (localOn) bleSetup();
#endif
    return;
  }
  for (const char* p : paths) server.on(p, HTTP_OPTIONS, localOptions);
  server.on("/api/info", [] { if (localAllowed()) server.send(200, "application/json", infoJson()); });
  server.on("/api/nonce", [] { if (!localAllowed()) return; newNonce(lnonce); lnonceAt = millis(); server.send(200, "text/plain", lnonce); });
  server.on("/api/login", HTTP_POST, [] {
    if (!localAllowed()) return;
    bool fresh = lnonce[0] && millis() - lnonceAt < 60000 && server.arg("n") == lnonce;
    String why = checkLogin(server.arg("h"), fresh ? lnonce : "", server.arg("c"));
    lnonce[0] = 0;                                              // every number works once only
    if (why.length()) { server.send(200, "application/json", "{\"ok\":false,\"e\":" + jsonText(why) + "}"); return; }
    server.send(200, "application/json", "{\"ok\":true,\"t\":\"" + newToken() + "\"}");
    Serial.println("Local page: logged in from " + server.client().remoteIP().toString());
  });
  server.on("/api/ui", [] { if (localAuth()) server.send(200, "application/json", uiJson()); });
  server.on("/api/state", [] { if (localAuth()) server.send(200, "application/json", localState()); });
  server.on("/api/cmd", HTTP_POST, [] {
    if (!localAuth()) return;
    String c = server.arg("c"); c.trim();
    if (!c.length() || c.length() > 120) { server.send(400, "text/plain", "Command missing or too long"); return; }
    server.send(200, "text/plain", runLocal(c, "local page"));
  });
  server.on("/api/logout", HTTP_POST, [] { if (!localAllowed()) return; dropToken(server.arg("t")); server.send(200, "text/plain", "OK"); });
#if defined(ZAPNODE_HAS_BLE)
  if (localOn) bleSetup();
#endif
  if (localOn) Serial.println((String("Local control ON: page at http://<board IP>/ once on ") + linkName() + " (type LOCAL in Serial Monitor)").c_str());
}

void localLoop() {
  if (localOn && hasLocalPage() && !mdnsOn && !setupMode && netUp()) {
    mdnsOn = MDNS.begin(MQTT_ID);
    if (mdnsOn) { MDNS.addService("http", "tcp", 80); Serial.println(localText()); }
  }
#if defined(ESP8266) || defined(ZAP_PICO)
  if (mdnsOn) MDNS.update();
#endif
#if defined(ZAPNODE_HAS_BLE)
  if (localOn) bleLoop();
#endif
}

#if defined(ZAPNODE_HAS_BLE)
// ---------- Bluetooth LE (Nordic UART service, like the Bluetooth test sketch) ----------
const char* NUS_SVC = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E";
const char* NUS_RX  = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E";   // phone writes here
const char* NUS_TX  = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E";   // board notifies here
NimBLECharacteristic* bleTx = nullptr;
QueueHandle_t bleQ = nullptr;                // lines from the phone, run in loop() (not in the Bluetooth task)
volatile bool bleConn = false, bleNew = false;
volatile uint16_t bleMtu = 23;
bool bleAuth = false;
char bleNonce[17] = "";
unsigned long bleLastState = 0;

struct BleLine { char s[124]; };
class ZapBleServer : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*, NimBLEConnInfo&) override { bleConn = true; bleNew = true; bleMtu = 23; }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override { bleConn = false; bleNew = true; NimBLEDevice::startAdvertising(); }
  void onMTUChange(uint16_t mtu, NimBLEConnInfo&) override { bleMtu = mtu; }
};
class ZapBleRx : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo&) override {
    std::string v = c->getValue();
    BleLine l; size_t n = 0;
    for (size_t i = 0; i <= v.size(); i++) {
      char ch = i < v.size() ? v[i] : '\n';
      if (ch == '\r') continue;
      if (ch == '\n') { if (n) { l.s[n] = 0; xQueueSend(bleQ, &l, 0); } n = 0; continue; }
      if (n < sizeof l.s - 1) l.s[n++] = ch;
    }
  }
};

void bleSend(const String& line) {
  if (!bleConn || !bleTx) return;
  String s = line + "\n";
  size_t part = bleMtu > 26 ? bleMtu - 3 : 20; if (part > 180) part = 180;
  for (size_t i = 0; i < s.length(); i += part) {
    size_t n = s.length() - i < part ? s.length() - i : part;
    bleTx->setValue((const uint8_t*)s.c_str() + i, n);
    bleTx->notify();
    delay(4);                                  // give the phone time for each piece
  }
}

void bleSetup() {
  bleQ = xQueueCreate(6, sizeof(BleLine));
  NimBLEDevice::init(bleName().c_str());
  NimBLEDevice::setMTU(247);
  NimBLEServer* srv = NimBLEDevice::createServer();
  srv->setCallbacks(new ZapBleServer());
  NimBLEService* svc = srv->createService(NUS_SVC);
  bleTx = svc->createCharacteristic(NUS_TX, NIMBLE_PROPERTY::NOTIFY);
  NimBLECharacteristic* rx = svc->createCharacteristic(NUS_RX, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  rx->setCallbacks(new ZapBleRx());
  svc->start();
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData ad, sr;
  ad.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  ad.addServiceUUID(NimBLEUUID(NUS_SVC));
  sr.setName(bleName().c_str());
  adv->setAdvertisementData(ad);
  adv->setScanResponseData(sr);
  adv->start();
  Serial.println("Bluetooth ON: " + bleName());
}

void bleLoop() {
  if (!bleQ) return;
  if (bleNew) { bleNew = false; bleAuth = false; bleNonce[0] = 0; Serial.println(bleConn ? "Bluetooth: phone connected" : "Bluetooth: phone left"); }
  BleLine l;
  while (xQueueReceive(bleQ, &l, 0) == pdTRUE) {
    String c = l.s; c.trim();
    String u = c; u.toUpperCase();
    if (u == "HELLO") { newNonce(bleNonce); bleSend(String("N ") + bleNonce); bleSend("I " + infoJson()); continue; }
    if (u.startsWith("LOGIN ")) {
      String a = c.substring(6); a.trim();
      bool isHmac = a.length() == 64 && bleNonce[0];
      String why = checkLogin(isHmac ? a : String(""), bleNonce, isHmac ? String("") : a);
      bleNonce[0] = 0;
      bleAuth = !why.length();
      bleSend(bleAuth ? String("OK LOGIN") : "ERR " + why);
      if (bleAuth) { Serial.println("Bluetooth: logged in"); bleSend("U " + uiJson()); bleSend("S " + localState()); bleLastState = millis(); }
      continue;
    }
    if (!bleAuth) { bleSend("ERR Please log in (HELLO, then LOGIN)"); continue; }
    if (u == "STATE") { bleSend("S " + localState()); continue; }
    if (u == "UI") { bleSend("U " + uiJson()); continue; }
    String r = runLocal(c, "Bluetooth");
    r.replace("\n", " | ");
    bleSend("R " + r);
    bleSend("S " + localState()); bleLastState = millis();
  }
  if (bleConn && bleAuth && millis() - bleLastState > 5000) { bleLastState = millis(); bleSend("S " + localState()); }
}
#endif
