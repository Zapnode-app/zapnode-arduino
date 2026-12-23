// ZapnodeSched.h: timers that run on the board itself (library 1.1.0), part of Zapnode.h.
// The app's switch timers are sent to the board by the server ("SCHEDJSON {...}") and kept in flash.
// The board runs them from its own clock, so they keep running when the internet or the server is down.
//
//   up to 8 timers; each = start time, stop time (optional), days, and the switch's own ON / OFF commands
//   clock = internet time (NTP) + the owner's time zone from the app, or Zapnode.setTime() from your own RTC
//   after a restart inside a timer's ON time (06:00-07:00, restart at 06:20) the board switches ON again
//   SCHED       : list the timers, clock, last and next run (app console or Serial Monitor)
//   SCHED CLEAR : delete the timers on the board (the app sends them again)
//
// Not a separate include: Zapnode.h includes it inside namespace zapnode_impl.
#pragma once

const int SCHED_MAX = 8;
const int SCHED_CMD = 40;                  // the app's commands are at most 40 characters
const int SCHED_JSON_MAX = 1000;           // kept in flash as received
struct Slot { int16_t a, b; uint8_t days; char on[SCHED_CMD + 1], off[SCHED_CMD + 1]; };
Slot slots[SCHED_MAX];
int nSlots = 0;
String schedVer = "";                      // version from the app; "" = none, or changed on the board
int16_t schedTz = 0;                       // minutes east of UTC (UTC+5:00 = 300)
long schedLastMin = -1;                    // last minute checked (local minutes since 1970), -1 = clock not seen yet
String schedLast = "";                     // "06:00 PIN 26 ON" for the SCHED reply
bool schedBootDone = false;                // the first-clock check after a start is done (1.1.2)
time_t manualTime = 0;                     // Zapnode.setTime(): time from the developer's RTC
unsigned long manualAt = 0;

#if defined(ZAP_EEPROM)
const int EE_SCHED = 512, EE_SIZE = EE_SCHED + SCHED_JSON_MAX + 24;   // 512-1535 = timers (1.1.0)
#endif

// ---- clock ----
time_t nowUtc() {
  time_t t = time(nullptr);
  if (t > 1700000000) return t;                                         // internet time is set
  if (manualTime) return manualTime + (time_t)((millis() - manualAt) / 1000);   // RTC time from the sketch
  return 0;
}
bool clockOk() { return nowUtc() != 0; }
long localMin() { time_t t = nowUtc(); return t ? (long)((t + (long)schedTz * 60) / 60) : -1; }
int weekMin(long m) { return (int)((m + 4L * 1440) % 10080); }          // 1 Jan 1970 was a Thursday; 0 = Sunday 00:00

String hm(int m) { m = ((m % 1440) + 1440) % 1440; char b[12]; snprintf(b, sizeof b, "%02d:%02d", m / 60, m % 60); return b; }
const char* const DAY_NAMES[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
String daysText(uint8_t d) {
  if (d == 0x7F) return "every day";
  String s; for (int i = 0; i < 7; i++) if (d & (1 << i)) { if (s.length()) s += " "; s += DAY_NAMES[i]; }
  return s;
}
int slotLen(const Slot& s) { int d = (s.b - s.a + 1440) % 1440; return d ? d : 1440; }   // minutes ON (over midnight is fine)

// ---- the small JSON reader for SCHEDJSON (only what the server sends: no escapes, no nesting beyond s[]) ----
struct JRead {
  const char* p; String err;
  void ws() { while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++; }
  bool eat(char c) { ws(); if (*p == c) { p++; return true; } return false; }
  bool str(String& out, int maxLen) {
    ws(); if (*p != '"') { err = "text expected"; return false; }
    p++; out = "";
    while (*p && *p != '"') { if (*p == '\\' || (uint8_t)*p < 32) { err = "special characters are not allowed"; return false; }
      if ((int)out.length() >= maxLen) { err = "text too long"; return false; } out += *p++; }
    if (*p != '"') { err = "text not closed"; return false; }
    p++; return true;
  }
  bool num(long& out) {
    ws(); char* e; out = strtol(p, &e, 10);
    if (e == p) { err = "number expected"; return false; }
    p = e; return true;
  }
  bool skip() {                            // a value we don't know (newer server): text, number, true/false/null
    ws(); if (*p == '"') { String t; return str(t, 400); }
    if (!strncmp(p, "true", 4)) { p += 4; return true; }
    if (!strncmp(p, "false", 5)) { p += 5; return true; }
    if (!strncmp(p, "null", 4)) { p += 4; return true; }
    long n; return num(n);
  }
};
int parseHM(const String& t) {              // "05:30" -> 330, "" -> -1, bad -> -2
  if (!t.length()) return -1;
  if (t.length() != 5 || t[2] != ':' || !isDigit(t[0]) || !isDigit(t[1]) || !isDigit(t[3]) || !isDigit(t[4])) return -2;
  int h = t.substring(0, 2).toInt(), m = t.substring(3).toInt();
  return h < 24 && m < 60 ? h * 60 + m : -2;
}
bool cmdOk(String& c) {                     // the app's switch commands only: letters, numbers, space _ . : -
  c.trim(); c.toUpperCase();
  if (!c.length() || c.length() > SCHED_CMD) return false;
  for (unsigned i = 0; i < c.length(); i++) { char ch = c[i];
    if (!(isAlphaNumeric(ch) || ch == ' ' || ch == '_' || ch == '.' || ch == ':' || ch == '-')) return false; }
  return !(c.startsWith("OTA") || c.startsWith("WIFI") || c.startsWith("SCHED"));   // never from a timer
}

// {"v":"7A3F09C1","tz":300,"s":[{"a":"05:30","b":"06:15","d":"0123456","on":"PIN 26 ON","off":"PIN 26 OFF"}]}
// fills out[] and returns the count, or -1 with err set
int parseSched(const String& json, Slot* out, String& ver, int16_t& tz, String& err) {
  JRead r{ json.c_str(), "" };
  int n = 0; bool gotV = false, gotS = false; tz = 0;
  if (!r.eat('{')) { err = "{ expected"; return -1; }
  if (!r.eat('}')) { do {
    String key; if (!r.str(key, 12)) { err = r.err; return -1; }
    if (!r.eat(':')) { err = ": expected"; return -1; }
    if (key == "v") {
      if (!r.str(ver, 9) || !ver.length()) { err = "v: " + (r.err.length() ? r.err : String("empty")); return -1; }
      ver.toUpperCase();
      for (unsigned i = 0; i < ver.length(); i++) if (!isAlphaNumeric(ver[i])) { err = "v: only 0-9 A-Z"; return -1; }
      gotV = true;
    } else if (key == "tz") {
      long t; if (!r.num(t) || t < -720 || t > 840) { err = "tz: minutes from UTC, -720 to 840"; return -1; }
      tz = (int16_t)t;
    } else if (key == "s") {
      gotS = true;
      if (!r.eat('[')) { err = "s: [ expected"; return -1; }
      if (!r.eat(']')) { do {
        if (n >= SCHED_MAX) { err = "more than " + String(SCHED_MAX) + " timers"; return -1; }
        Slot& s = out[n]; String a, b, d, on, off;
        if (!r.eat('{')) { err = "timer " + String(n + 1) + ": { expected"; return -1; }
        bool empty = r.eat('}');
        if (!empty) { do {
          String k; if (!r.str(k, 12) || !r.eat(':')) { err = "timer " + String(n + 1) + ": bad name"; return -1; }
          bool ok = k == "a" ? r.str(a, 5) : k == "b" ? r.str(b, 5) : k == "d" ? r.str(d, 7)
                  : k == "on" ? r.str(on, SCHED_CMD) : k == "off" ? r.str(off, SCHED_CMD) : r.skip();
          if (!ok) { err = "timer " + String(n + 1) + " " + k + ": " + r.err; return -1; }
        } while (r.eat(','));
        if (!r.eat('}')) { err = "timer " + String(n + 1) + ": } expected"; return -1; } }
        String t = "timer " + String(n + 1) + ": ";
        s.a = parseHM(a); s.b = parseHM(b);
        if (s.a < 0) { err = t + "start must be HH:MM"; return -1; }
        if (s.b == -2) { err = t + "stop must be HH:MM or empty"; return -1; }
        s.days = 0;
        for (unsigned i = 0; i < d.length(); i++) { if (d[i] < '0' || d[i] > '6') { err = t + "days are 0-6 (0 = Sunday)"; return -1; } s.days |= 1 << (d[i] - '0'); }
        if (!s.days) { err = t + "no days"; return -1; }
        if (!cmdOk(on)) { err = t + "ON command not allowed"; return -1; }
        if (off.length() && !cmdOk(off)) { err = t + "OFF command not allowed"; return -1; }
        if (s.b < 0) off = "";              // no stop time: the OFF command is not used
        strncpy(s.on, on.c_str(), SCHED_CMD); s.on[SCHED_CMD] = 0;
        strncpy(s.off, off.c_str(), SCHED_CMD); s.off[SCHED_CMD] = 0;
        n++;
      } while (r.eat(','));
      if (!r.eat(']')) { err = "s: ] expected"; return -1; } }
    } else if (!r.skip()) { err = key + ": " + r.err; return -1; }
  } while (r.eat(','));
  if (!r.eat('}')) { err = "} expected"; return -1; } }
  if (!gotV || !gotS) { err = "v and s are needed"; return -1; }
  return n;
}

// ---- flash ----
void schedSaveRaw(const String& json) {
#if defined(ZAP_EEPROM)
  for (int i = 0; i < SCHED_JSON_MAX + 1; i++) EEPROM.write(EE_SCHED + i, i < (int)json.length() ? json[i] : 0);
  EEPROM.commit();
#else
  Preferences p; p.begin("zapsched", false); p.putString("j", json); p.end();
#endif
}
String schedLoadRaw() {
#if defined(ZAP_EEPROM)
  String s;
  for (int i = 0; i < SCHED_JSON_MAX; i++) { uint8_t b = EEPROM.read(EE_SCHED + i); if (b == 0 || b == 255) break; s += (char)b; }
  return s;
#else
  Preferences p; p.begin("zapsched", true); String s = p.getString("j", ""); p.end(); return s;
#endif
}
void schedLoad() {
  String j = schedLoadRaw(), v, err; int16_t tz;
  if (!j.length()) return;
  int n = parseSched(j, slots, v, tz, err);
  if (n < 0) { Serial.println("Saved timers are broken (" + err + "), the app sends them again"); nSlots = 0; return; }
  nSlots = n; schedVer = v; schedTz = tz;
  Serial.printf("Timers on the board: %d (version %s)\n", nSlots, schedVer.c_str());
}

String schedList();
void schedCatchUp(long m);
bool slotInside(const Slot& s, long m);
void schedRun(const char* cmd, long m);
// "SCHEDJSON {...}" from the server (case kept)
String schedCommand(const String& json) {
  if (json.length() > SCHED_JSON_MAX) return "SCHEDJSON: bad, longer than " + String(SCHED_JSON_MAX) + " characters";
  Slot tmp[SCHED_MAX]; String v, err; int16_t tz;
  int n = parseSched(json, tmp, v, tz, err);
  if (n < 0) return "SCHEDJSON: bad, " + err;
  if (v == schedVer && tz == schedTz && n == nSlots && !memcmp(slots, tmp, sizeof(Slot) * n))
    return "Schedule from app saved (" + schedVer + "), " + String(nSlots) + (nSlots == 1 ? " timer" : " timers") + " (no change)";
  bool isNew[SCHED_MAX];                     // timers that were not on the board before (or changed)
  for (int i = 0; i < n; i++) { isNew[i] = true; for (int k = 0; k < nSlots; k++) if (!memcmp(&tmp[i], &slots[k], sizeof(Slot))) isNew[i] = false; }
  memcpy(slots, tmp, sizeof tmp); nSlots = n; schedVer = v; schedTz = tz;
  schedSaveRaw(json);
  if (schedBootDone && clockOk()) {          // clock already running: count from now, and a NEW timer that is in its
    long m = localMin(); schedLastMin = m;   // ON time right now switches ON at once (it arrived late, e.g. board was off)
    for (int i = 0; i < nSlots; i++) if (isNew[i] && slotInside(slots[i], m)) { Serial.printf("New timer %d is in its ON time now: switching ON\n", i + 1); schedRun(slots[i].on, m); }
  }                                          // no clock yet: the restart check switches ON when the clock comes
  stateDue = true;
  return "Schedule from app saved (" + schedVer + "), " + String(nSlots) + (nSlots == 1 ? " timer" : " timers");
}

// ---- running ----
void schedRun(const char* cmd, long m) {
  schedLast = hm(weekMin(m) % 1440) + " " + cmd;
  Serial.println("Timer: " + schedLast);
  String was = cmdFrom; cmdFrom = "timer";  // the reply says "(timer)"; offline it is told to the app later
  onCommand(cmd);
  cmdFrom = was;
}
void schedFire(long m) {                    // everything due in local minute m: stops first, then starts
  int w = weekMin(m);
  for (int i = 0; i < nSlots; i++) { Slot& s = slots[i];
    if (s.b < 0 || !s.off[0]) continue;
    int st = (w - slotLen(s) + 10080) % 10080;        // the start this stop belongs to
    if (st % 1440 == s.a && (s.days & (1 << (st / 1440)))) schedRun(s.off, m); }
  for (int i = 0; i < nSlots; i++) { Slot& s = slots[i];
    if (w % 1440 == s.a && (s.days & (1 << (w / 1440)))) schedRun(s.on, m); }
}
bool slotInside(const Slot& s, long m) {    // inside a start-stop time now?
  if (s.b < 0) return false;
  int w = weekMin(m);
  for (int d = 0; d < 7; d++) if (s.days & (1 << d)) { int st = d * 1440 + s.a;
    if ((w - st + 10080) % 10080 < slotLen(s)) return true; }
  return false;
}
void schedResume(long m) {                  // after a restart (or a clock jump) inside an ON time: switch ON again
  int n = 0;
  for (int i = 0; i < nSlots; i++) if (slotInside(slots[i], m)) { Serial.printf("Timer %d is in its ON time now: switching ON again\n", i + 1); schedRun(slots[i].on, m); n++; }
  if (!n) Serial.printf("Clock %s: no timer is in its ON time now\n", hm(weekMin(m) % 1440).c_str());
}
void schedLoop() {
  static unsigned long last = 0;
  static bool clockWas = false;
  if (millis() - last < 1000) return;
  last = millis();
  bool ok = clockOk();
  if (ok != clockWas) { clockWas = ok; stateDue = true; if (ok) Serial.println("Clock is set: timers on the board can run"); }
  if (!nSlots) { schedLastMin = -1; if (ok) schedBootDone = true; return; }
  long m = localMin();
  if (m < 0) return;
  if (schedLastMin < 0) { schedLastMin = m; if (!schedBootDone) { schedBootDone = true; schedCatchUp(m); } return; }   // first clock after a start
  if (m < schedLastMin || m - schedLastMin > 1440) { schedLastMin = m; schedResume(m); return; }   // the clock jumped
  while (schedLastMin < m) schedFire(++schedLastMin);   // also the minutes missed while the board was busy
}

String schedNext() {                        // next start/stop within 7 days
  long m = localMin(); if (m < 0 || !nSlots) return "";
  for (long x = m + 1; x <= m + 10080; x++) {
    int w = weekMin(x);
    for (int i = 0; i < nSlots; i++) { Slot& s = slots[i];
      if (s.b >= 0 && s.off[0]) { int st = (w - slotLen(s) + 10080) % 10080;
        if (st % 1440 == s.a && (s.days & (1 << (st / 1440)))) return String(DAY_NAMES[w / 1440]) + " " + hm(w % 1440) + " " + s.off; }
      if (w % 1440 == s.a && (s.days & (1 << (w / 1440)))) return String(DAY_NAMES[w / 1440]) + " " + hm(w % 1440) + " " + s.on;
    }
  }
  return "";
}
String tzText() { int a = abs(schedTz); return String("UTC") + (schedTz < 0 ? "-" : "+") + (a / 60) + ":" + (a % 60 < 10 ? "0" : "") + (a % 60); }
String schedList() {
  String s = "Timers: " + String(nSlots) + ", version " + (schedVer.length() ? schedVer : String("none")) +
             ", clock " + (clockOk() ? "OK (" + tzText() + ")" : String("NOT set (no internet time since power ON)"));
  if (schedLast.length()) s += ", last run " + schedLast;
  String nx = schedNext(); if (nx.length()) s += ", next " + nx;
  for (int i = 0; i < nSlots; i++) { Slot& t = slots[i];
    s += "\n" + String(i + 1) + ") " + hm(t.a) + (t.b >= 0 ? "-" + hm(t.b) : String("")) + " " + daysText(t.days) + ": " + t.on + (t.off[0] ? String(" / ") + t.off : String("")); }
  return s;
}
String schedClear() {
  nSlots = 0; schedVer = ""; schedSaveRaw(""); stateDue = true;
  return "Timers on the board deleted. The app sends them again when it is online.";
}
String schedState() { return String(",\"schedVer\":\"") + schedVer + "\",\"clock\":" + (clockOk() ? "true" : "false"); }

// ---------- 1.1.2: last ON/OFF of each switch, back after a power cut ----------
// Every ON/OFF (app, timer, local page, Bluetooth, Serial) is kept in flash with its time: "P26" = PIN 26, "FAN" = your command.
// At power-up the board switches ON again what was ON (not for Zapnode.startOff() switches).
// When the clock is set, a timer start or stop that came while the board was off (newer than the last change) wins.
const int LAST_MAX = 16;
struct LastSw { char key[13]; uint8_t on; uint32_t t; };   // t = UTC seconds of the change, 0 = no clock then
LastSw lastSw[LAST_MAX]; int nLast = 0;
char offKeys[LAST_MAX][13]; int nOffKeys = 0;               // Zapnode.startOff(): stays OFF after a power cut
bool lastDirty = false; unsigned long lastDirtyAt = 0;
bool restoring = false;
#if defined(ZAP_EEPROM)
const int EE_LAST = EE_SIZE, EE_LAST_SIZE = 2 + LAST_MAX * sizeof(LastSw);   // after the timers (1.1.2)
const int EE_SIZE2 = EE_LAST + EE_LAST_SIZE + 8;
#endif

String keyOf(String c) {                     // "PIN 26 ON" -> "P26", "fan off" -> "FAN"
  c.trim(); c.toUpperCase();
  if (c.startsWith("PIN ")) { String r = c.substring(4); r.trim(); return "P" + String((int)r.toInt()); }
  int sp = c.indexOf(' ');
  String k = sp > 0 ? c.substring(0, sp) : c;
  return k.length() > 12 ? k.substring(0, 12) : k;
}
bool isOffKey(const String& k) { for (int i = 0; i < nOffKeys; i++) if (k == offKeys[i]) return true; return false; }
LastSw* findLast(const String& k) { for (int i = 0; i < nLast; i++) if (k == lastSw[i].key) return &lastSw[i]; return nullptr; }

void rememberSwitch(const String& key, bool on) {   // called by PIN ON/OFF and your onCommand ON/OFF
  if (restoring) return;
  LastSw* s = findLast(key);
  if (!s) { if (nLast >= LAST_MAX) return; s = &lastSw[nLast++]; strncpy(s->key, key.c_str(), 12); s->key[12] = 0; s->on = 2; }
  uint32_t t = (uint32_t)nowUtc();
  if (s->on == (on ? 1 : 0) && (!t || s->t)) { s->t = t ? t : s->t; return; }   // same state: no flash write
  s->on = on ? 1 : 0; s->t = t;
  lastDirty = true; lastDirtyAt = millis();
}
void lastSave() {
#if defined(ZAP_EEPROM)
  EEPROM.write(EE_LAST, 0x5A); EEPROM.write(EE_LAST + 1, (uint8_t)nLast);
  for (int i = 0; i < LAST_MAX; i++) EEPROM.put(EE_LAST + 2 + i * sizeof(LastSw), lastSw[i]);
  EEPROM.commit();
#else
  Preferences p; p.begin("zaplast", false); p.putBytes("s", lastSw, sizeof(LastSw) * nLast); p.end();
#endif
}
void lastLoad() {
#if defined(ZAP_EEPROM)
  if (EEPROM.read(EE_LAST) != 0x5A) return;
  nLast = min((int)EEPROM.read(EE_LAST + 1), LAST_MAX);
  for (int i = 0; i < nLast; i++) EEPROM.get(EE_LAST + 2 + i * sizeof(LastSw), lastSw[i]);
#else
  Preferences p; p.begin("zaplast", true);
  size_t n = p.getBytesLength("s");
  if (n && n % sizeof(LastSw) == 0 && n <= sizeof lastSw) { p.getBytes("s", lastSw, n); nLast = n / sizeof(LastSw); }
  p.end();
#endif
  for (int i = 0; i < nLast; i++) { lastSw[i].key[12] = 0; if (lastSw[i].on > 1) lastSw[i].on = 0; }
}
void lastLoop() {                                   // flash write 2 s after the last change (fewer writes)
  if (lastDirty && millis() - lastDirtyAt > 2000) { lastDirty = false; lastSave(); }
}
String cmdForKey(const String& k, bool on) {
  if (k[0] == 'P' && k.length() > 1 && isDigit(k[1])) return "PIN " + k.substring(1) + (on ? " ON" : " OFF");
  return k + (on ? " ON" : " OFF");
}
// at the first run(): your setup() is done, so your onCommand functions are ready
void lastRestore() {
  int n = 0;
  for (int i = 0; i < nLast; i++) {
    String k = lastSw[i].key;
    if (!lastSw[i].on) continue;
    if (isOffKey(k)) { Serial.println("Power-up: " + k + " was ON, stays OFF (startOff)"); continue; }
    Serial.println("Power-up: " + k + " was ON before, switching ON again");
    restoring = true;
    String was = cmdFrom; cmdFrom = "power-up"; onCommand(cmdForKey(k, true)); cmdFrom = was;
    restoring = false; n++;
  }
  if (!n && nLast) Serial.println("Power-up: all switches were OFF");
}

// the latest timer start or stop for this key at or before local minute m (within 7 days): returns its local minute, or -1
long lastEvent(const String& key, long m, bool& onOut) {
  long best = -1;
  for (int i = 0; i < nSlots; i++) { Slot& s = slots[i];
    bool onK = keyOf(s.on) == key, offK = s.b >= 0 && s.off[0] && keyOf(s.off) == key;
    if (!onK && !offK) continue;
    int w = weekMin(m);
    for (int d = 0; d < 7; d++) if (s.days & (1 << d)) {
      int st = d * 1440 + s.a;
      long back = (w - st + 10080) % 10080;                       // minutes since that start
      if (onK && (m - back > best || (m - back == best && !onOut))) { best = m - back; onOut = true; }   // same minute: ON wins
      if (offK) { long backOff = back - slotLen(s); if (backOff < 0) backOff += 10080;
        if (m - backOff > best) { best = m - backOff; onOut = false; } }
    }
  }
  return best;
}
// clock just set after a start: what the timers did while the board was off
void schedCatchUp(long m) {
  String done = "|";
  for (int i = 0; i < nSlots; i++) for (int pass = 0; pass < 2; pass++) {
    String k = keyOf(pass ? slots[i].off : slots[i].on);
    if (pass && (!slots[i].off[0] || slots[i].b < 0)) continue;
    if (done.indexOf("|" + k + "|") >= 0) continue;
    done += k + "|";
    bool on = false; long ev = lastEvent(k, m, on);
    if (ev < 0) continue;
    LastSw* ls = findLast(k);
    uint32_t evUtc = (uint32_t)((ev * 60) - (long)schedTz * 60);
    bool nowOn = ls && ls->on == 1;
    if (!ls || !ls->t) {                                        // no known last change: only "inside an ON time now" counts
      bool inside = false;
      for (int j = 0; j < nSlots; j++) if (keyOf(slots[j].on) == k && slotInside(slots[j], m)) inside = true;
      if (!inside || nowOn) continue;
      on = true;
    } else {
      if (ls->t >= evUtc) continue;                             // the last change came after that timer: it stays (later wins)
      if (on == nowOn) continue;                                // already right
    }
    if (on && isOffKey(k)) { Serial.println("Timer: " + k + " stays OFF after a power cut (startOff)"); continue; }
    Serial.printf("Timer %s at %s %s while the board was off: switching %s now\n", k.c_str(), hm(weekMin(ev) % 1440).c_str(),
                  on ? "started" : "stopped", on ? "ON" : "OFF");
    schedRun(cmdForKey(k, on).c_str(), m);
  }
}
String clockHM() { long m = localMin(); return m < 0 ? String("") : hm(weekMin(m) % 1440) + " "; }
