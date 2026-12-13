// eksi6 - Wi-Fi bench test firmware (no RC needed)
// ------------------------------------------------------------------
// Drives the throttle outputs (green wires) straight from a web page,
// so we can find the voltage where the wheels start and check the wiring.
//
// Upload:   pio run -e web -t upload
// Monitor:  pio device monitor -e web
//
// First start (or type  w  + Enter in the monitor within 5 s of reset):
//   the ESP asks for Wi-Fi name and password and stores them in its flash.
// Then it prints:  Open  http://eksi6.local  or  http://192.168.x.x
// If the Wi-Fi does not connect, it makes its own network
//   "eksi6-test", password "eksi6test", page at http://192.168.4.1
//
// Build 15+: asynchronous web server + WebSocket control, so a slow or broken browser
// connection can never freeze the ESP. Own network "eksi6" (pw eksi6robot, http://192.168.4.1)
// is always on next to the home Wi-Fi, for a direct link when the router signal is weak.
//
// SAFETY: wheels off the ground. The page sends a command every 100 ms; if it stops
// (tab closed, Wi-Fi lost, laptop asleep) both sides ramp down to 0.
// Speed = start voltage + fraction * (max - start), ramped over the ramp time.

#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <ArduinoOTA.h>
#include <Update.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <WiFiUdp.h>
#include <esp_task_wdt.h>
#include <memory>

// Build number, set by GitHub Actions (PLATFORMIO_BUILD_FLAGS=-DFW_BUILD=<run number>). 0 = built on a laptop.
#ifndef FW_BUILD
#define FW_BUILD 0
#endif
// "Update from GitHub" button: the ESP downloads the newest build that GitHub Actions published here.
const char *FW_URL  = "https://github.com/vikgr/eksi6/releases/download/web-latest/firmware.bin";
const char *VER_URL = "https://github.com/vikgr/eksi6/releases/download/web-latest/version.txt";

// Same pins as the chassis firmware (green-board screws in brackets)
// const int PIN_SPD_L = 25;   // left throttle  -> controllers 1,2,3 green wire  [P25]  (see Side L/R below)
// const int PIN_SPD_R = 26;   // right throttle -> controllers 4,5,6 green wire  [P26]  (see Side L/R below)
// const int PIN_DIR_L = 27;   // reverse switch left  (only once the transistor is built)  (see Side L/R below)
// const int PIN_DIR_R = 14;   // reverse switch right (only once the transistor is built)  (see Side L/R below)
const int PIN_BRAKE = 23;   // brake line (only once the transistor is built)

// Reverse wiring option. The reverse plug (white + black) of each controller is shorted to reverse.
//  true  = DIODE hack: white wires -> diode (stripe/cathode towards the ESP screw) -> ESP pin.
//          ESP pin LOW = reverse, ESP pin floating = forward. No transistor needed.
//  false = 2N7000/BS107 switch as in the wiring sheet: ESP pin HIGH = reverse.
const bool REVERSE_WITH_DIODE = false;   // Vik uses BS107 transistors (2026-12-07)

const float V_MAX            = 3.20f;  // DAC limit
const uint32_t HEARTBEAT_TIMEOUT_MS = 1500;  // page sends every 100 ms; short Wi-Fi gaps keep the last command,
                                             // after 1.5 s without commands the wheels ramp down
const char *AP_SSID = "eksi6", *AP_PASS = "eksi6robot";   // always-on direct network
const uint32_t REVERSE_PAUSE_MS     = 400;  // standstill before flipping direction
const float CAL_V0 = 0.90f, CAL_RATE = 0.10f;  // "find start" sweep: from 0.9 V, +0.1 V per second

Preferences prefs;
WiFiUDP udp;
const uint16_t TELEMETRY_PORT = 4210;      // laptop: python3 tools/telemetry.py
const uint32_t WDT_TIMEOUT_MS = 8000;      // loop stuck longer than this -> automatic restart
String wifiSsid, wifiPass;
uint32_t bootCount = 0;

// small event log (last 24 events), also sent as telemetry
struct Ev { uint32_t t; char msg[48]; };
Ev evLog[24]; int evHead = 0, evCount = 0;
void sendEventUdp(const char *msg);
void logEvent(const char *fmt, ...) {
  char m[48]; va_list a; va_start(a, fmt); vsnprintf(m, sizeof m, fmt, a); va_end(a);
  evLog[evHead].t = millis() / 1000; strncpy(evLog[evHead].msg, m, sizeof m);
  evHead = (evHead + 1) % 24; if (evCount < 24) evCount++;
  Serial.printf("[event] %s\n", m);
  sendEventUdp(m);
}
void wdtPause()  { esp_task_wdt_delete(NULL); }   // before long blocking work (updates)

AsyncWebServer server(80);
AsyncWebSocket ws("/ws");

// ---- Over-the-air update ----
// From the laptop:  pio run -e web_ota -t upload          (PlatformIO, password below)
// Or in a browser:  http://eksi6.local/update  -> pick firmware.bin -> Upload
const char *OTA_USER = "eksi6";
const char *OTA_PASS = "eksi6update";   // change it here (both ways use it), re-upload once by USB

const char UPDATE_PAGE[] PROGMEM = R"HTML(<!doctype html><html><head><meta name="viewport" content="width=device-width,initial-scale=1">
<title>eksi6 update</title><style>body{font-family:system-ui;background:#2b2d31;color:#eee;padding:16px}button,input{font-size:18px;padding:10px}
#bar{height:22px;background:#555;border-radius:8px;margin-top:12px}#fill{height:100%;width:0;background:#ff8a1f;border-radius:8px}</style></head><body>
<h2 style="color:#ff8a1f">eksi6 firmware update</h2>
<p>File: <b>firmware/.pio/build/<i>web</i>/firmware.bin</b> (run <code>pio run -e web</code> first)</p>
<input type="file" id="f" accept=".bin"> <button onclick="go()">Upload</button>
<div id="bar"><div id="fill"></div></div><p id="msg"></p>
<script>
function go(){const f=document.getElementById('f').files[0];if(!f)return;
 const x=new XMLHttpRequest();const fd=new FormData();fd.append('fw',f);
 x.upload.onprogress=e=>{document.getElementById('fill').style.width=(100*e.loaded/e.total)+'%';};
 x.onload=()=>{document.getElementById('msg').textContent=x.responseText+(x.status==200?' - restarting, the page comes back in ~15 s.':'');
   if(x.status==200)setTimeout(()=>location.href='/',15000);};
 x.open('POST','/update');x.send(fd);}
</script></body></html>)HTML";

void motorsOff();   // defined below


// settings, sent by the page each heartbeat
float vStart = 1.40f, vStartR = 1.40f, vMax = 2.00f, rampSec = 12.0f;   // vStart = left side
const float SOFT_START_V = 0.15f;   // creep up from just below the start voltage, so the wheel starts gently
const float JERK_TIME_S  = 1.5f;    // time to build up to full acceleration (S-curve)
bool brake = false;
int calMode = 0;   // 0 off, 1 find start LEFT, 2 find start RIGHT
float calV = 0;
volatile uint32_t lastBeat = 0;
uint32_t lastLoop = 0, lastPrint = 0;
bool timedOut = true;
volatile bool otaBusy = false;   // during an update the motors stay off
volatile bool restartRequested = false, checkRequested = false;
volatile long latestBuild = -2;   // -2 = not asked, -3 = asking, -1 = failed
uint32_t linkTimeouts = 0, maxGapMs = 0, wifiDrops = 0;
uint32_t gapWin = 0;   // slowest page message in the current telemetry window

struct Side {
  int spdPin, dirPin;
  float target = 0;     // -1..+1 from the page
  float mag = 0;        // current speed fraction 0..1
  float rate = 0;       // current change of mag per second (S-curve state)
  int dir = 1;          // +1 forward, -1 reverse
  uint32_t zeroSince = 0;
  float volts = 0;
};
Side L{25, 27}, R{26, 14};

// ---- safety cap: no command can ask for more than this fraction of full speed ----
float maxFrac = 0.35f;

// ---- drive trace: last 90 s, 10 samples per second, downloadable as /trace.csv ----
struct Tr { uint32_t ms; int16_t tL, tR, mL, mR; uint16_t vL, vR; int8_t dL, dR; uint16_t gap; uint8_t link; };
const int TRN = 900;
Tr *trace = nullptr; int trHead = 0, trCount = 0;

void motorsOff() {
  L.target = R.target = 0; L.mag = R.mag = 0; L.volts = R.volts = 0; calMode = 0;
  dacWrite(L.spdPin, 0); dacWrite(R.spdPin, 0);
}

int dirState[40];   // last state written per pin: -1 unknown, 0 forward, 1 reverse
void setDirPin(int pin, bool reverse) {
  static bool init = false;
  if (!init) { for (int i = 0; i < 40; i++) dirState[i] = -1; init = true; }
  if (dirState[pin] == (int)reverse) return;   // re-configuring a pin every loop can glitch it
  dirState[pin] = reverse;
  if (REVERSE_WITH_DIODE) {
    if (reverse) { pinMode(pin, OUTPUT); digitalWrite(pin, LOW); }
    else pinMode(pin, INPUT);             // floating: diode blocks, controller sees "forward"
  } else {
    pinMode(pin, OUTPUT); digitalWrite(pin, reverse ? HIGH : LOW);
  }
}

// ================= HOTRC DS-600 receiver (F-06A) on the LEFT screw strip =================
// CH1 steering wheel -> screw P0  (= GPIO16)      CH3 ARM switch   -> screw P17 (= GPIO18)
// CH2 trigger        -> screw P4  (= GPIO17)      CH4 speed switch -> screw P5  (= GPIO19)
// Receiver power: + to the 5V screw (right strip, top), - to a GND screw.
// Measured on Vik's DS-600: CH1 1031..2031 (centre ~1531), CH2 1080..2080 (rest ~1550),
// CH3 1000 = off / 2000 = ARMED, CH4 ~2000 = TURTLE / ~1000 = RABBIT.
const int RC_PIN[4] = {16, 17, 18, 19};
const float KMH_TURTLE = 1.0f, KMH_RABBIT = 3.0f;   // top speed of each mode (needs the km/h calibration)
const bool RC_INVERT_STEER = false, RC_INVERT_THR = false;   // flip if the wheel/trigger work the wrong way
const float RC_DEADBAND = 0.08f;
volatile uint32_t rcRise[4] = {0}, rcWidth[4] = {1500, 1500, 1000, 1000}, rcLast[4] = {0};
// Pulses are timed by the MCPWM capture hardware (exact to 0.1 us, not disturbed by Wi-Fi).
volatile uint32_t rcTicksPerUs = 80;
static bool IRAM_ATTR rcCap(mcpwm_cap_channel_handle_t ch, const mcpwm_capture_event_data_t *ed, void *user) {
  int i = (int)(intptr_t)user;
  if (ed->cap_edge == MCPWM_CAP_EDGE_POS) rcRise[i] = ed->cap_value;
  else { uint32_t w = (ed->cap_value - rcRise[i]) / rcTicksPerUs;
    if (w > 600 && w < 2500) { rcWidth[i] = w; rcLast[i] = millis(); } }
  return false;
}
void rcBegin() {
  mcpwm_cap_timer_handle_t tmr[2] = {nullptr, nullptr};
  for (int g = 0; g < 2; g++) {
    mcpwm_capture_timer_config_t tc = {};
    tc.group_id = g; tc.clk_src = MCPWM_CAPTURE_CLK_SRC_DEFAULT;
    if (mcpwm_new_capture_timer(&tc, &tmr[g]) != ESP_OK) { logEvent("RC capture timer %d failed", g); return; }
    uint32_t res = 0; mcpwm_capture_timer_get_resolution(tmr[g], &res); if (res) rcTicksPerUs = res / 1000000;
  }
  for (int i = 0; i < 4; i++) {
    mcpwm_capture_channel_config_t cc = {};
    cc.gpio_num = RC_PIN[i]; cc.prescale = 1; cc.flags.pos_edge = 1; cc.flags.neg_edge = 1;
    mcpwm_cap_channel_handle_t ch = nullptr;
    if (mcpwm_new_capture_channel(tmr[i < 3 ? 0 : 1], &cc, &ch) != ESP_OK) { logEvent("RC channel %d failed", i + 1); continue; }
    mcpwm_capture_event_callbacks_t cb = {}; cb.on_cap = rcCap;
    mcpwm_capture_channel_register_event_callbacks(ch, &cb, (void *)(intptr_t)i);
    mcpwm_capture_channel_enable(ch);
  }
  for (int g = 0; g < 2; g++) { mcpwm_capture_timer_enable(tmr[g]); mcpwm_capture_timer_start(tmr[g]); }
  logEvent("RC capture ready (%lu ticks/us)", (unsigned long)rcTicksPerUs);
}

float kmhPerVolt = 9.6f;    // speed gained per volt above the start voltage (estimate; calibrate on the page)
float rcCentre1 = 1500, rcCentre2 = 1500;
bool rcCentred = false, rcArmed = false, rcSignal = false, rcRabbit = false;
volatile bool rcDriving = false;   // the remote is moving the robot -> web commands are ignored
float rcTop = 0;                   // voltage at full trigger in the current mode
uint32_t rcIdleSince = 0;

float rcNorm(uint32_t w, float centre) {
  float v = ((int)w - centre) / 500.0f;
  if (fabsf(v) < RC_DEADBAND) return 0;
  v = (v > 0) ? (v - RC_DEADBAND) / (1 - RC_DEADBAND) : (v + RC_DEADBAND) / (1 - RC_DEADBAND);
  return constrain(v, -1.0f, 1.0f);
}

void rcUpdate(uint32_t now) {
  bool sig = (now - rcLast[0] < 400) && (now - rcLast[1] < 400);   // wheel + trigger alive (CH3 stale = disarmed)
  if (sig != rcSignal) { rcSignal = sig; logEvent(sig ? "RC signal OK" : "RC signal LOST"); }
  if (!sig) { rcArmed = false; if (rcDriving) { rcDriving = false; L.target = R.target = 0; } return; }
  static int n = 0; static uint32_t s1 = 0, s2 = 0;
  if (!rcCentred) {                                  // learn centres: transmitter on, wheel + trigger released
    s1 += rcWidth[0]; s2 += rcWidth[1];
    if (++n >= 50) { float c1 = s1 / 50.0f, c2 = s2 / 50.0f;
      if (c1 > 1400 && c1 < 1650) rcCentre1 = c1; if (c2 > 1400 && c2 < 1650) rcCentre2 = c2;
      rcCentred = true; logEvent("RC centres %d / %d", (int)rcCentre1, (int)rcCentre2); }
    return;
  }
  float steer = rcNorm(rcWidth[0], rcCentre1), thr = rcNorm(rcWidth[1], rcCentre2);
  if (RC_INVERT_STEER) steer = -steer;
  if (RC_INVERT_THR) thr = -thr;
  bool armSw = (now - rcLast[2] < 400) && rcWidth[2] > 1700;
  if (!armSw && rcArmed) { rcArmed = false; logEvent("RC disarmed"); }
  if (armSw && !rcArmed && thr == 0 && steer == 0) { rcArmed = true; logEvent("RC armed"); }
  rcRabbit = (now - rcLast[3] < 400) && rcWidth[3] < 1300;
  float vS = max(vStart, vStartR);
  rcTop = constrain(vS + (rcRabbit ? KMH_RABBIT : KMH_TURTLE) / max(kmhPerVolt, 1.0f), vS + 0.05f, V_MAX);
  bool active = rcArmed && (thr != 0 || steer != 0);
  if (active) rcIdleSince = 0; else if (!rcIdleSince) rcIdleSince = now;
  bool driving = rcArmed && (active || (rcIdleSince && now - rcIdleSince < 1000));
  if (!driving) { if (rcDriving) { rcDriving = false; L.target = R.target = 0; } return; }
  rcDriving = true;
  float l, r;
  if (thr == 0) { l = steer; r = -steer; }                         // wheel only: turn on the spot
  else { l = thr + 0.6f * steer * fabsf(thr); r = thr - 0.6f * steer * fabsf(thr);   // arc
         float m = max(1.0f, max(fabsf(l), fabsf(r))); l /= m; r /= m; }
  // any trigger past the deadband starts at the start voltage (not below it), so both sides really turn
  L.target = l; R.target = r;
  lastBeat = now;                                                  // remote counts as a live controller
}

// ---- settings kept in flash, so the remote works with the same tuning without a page ----
bool cfgDirty = false; uint32_t cfgChanged = 0;
void loadCfg() {
  vStart = prefs.getFloat("vs", 1.60f); vStartR = prefs.getFloat("vsr", vStart);
  vMax = prefs.getFloat("vm", 1.85f); rampSec = prefs.getFloat("rt", 15.0f);
  kmhPerVolt = prefs.getFloat("kpv", 9.6f); maxFrac = prefs.getFloat("mx", 0.35f);
}
void saveCfgIfNeeded(uint32_t now) {
  if (!cfgDirty || now - cfgChanged < 5000) return;
  cfgDirty = false;
  prefs.putFloat("vs", vStart); prefs.putFloat("vsr", vStartR); prefs.putFloat("vm", vMax);
  prefs.putFloat("rt", rampSec); prefs.putFloat("kpv", kmhPerVolt); prefs.putFloat("mx", maxFrac);
  logEvent("settings saved");
}
void setCfg(float &var, float v) { if (fabsf(var - v) > 0.0005f) { var = v; cfgDirty = true; cfgChanged = millis(); } }

void updateSide(Side &s, float dt, uint32_t now) {
  float t = timedOut ? 0 : s.target;
  int want = (t > 0.001f) ? 1 : (t < -0.001f ? -1 : 0);
  float goal = (want == 0 || want == s.dir) ? fabsf(t) : 0;   // must stop before reversing
  // S-curve: the rate of change itself ramps up and down (no jerk at start, no jerk at the target)
  float maxRate = 1.0f / max(rampSec, 2.0f);              // full speed change takes rampSec seconds
  if (goal < s.mag) maxRate *= 1.3f;                       // slowing down slightly quicker (no brakes yet)
  float acc = maxRate / JERK_TIME_S;
  float dist = goal - s.mag;
  float near = sqrtf(2.0f * acc * fabsf(dist));            // ease in to the target
  float wantRate = copysignf(min(maxRate, near), dist);
  if (s.rate < wantRate) s.rate = min(wantRate, s.rate + acc * dt); else s.rate = max(wantRate, s.rate - acc * dt);
  float nm = s.mag + s.rate * dt;
  if ((dist > 0 && nm > goal) || (dist < 0 && nm < goal) || fabsf(dist) < 0.0005f) { nm = goal; s.rate = 0; }
  s.mag = constrain(nm, 0.0f, 1.0f);
  if (s.mag > 0.0005f) s.zeroSince = now;
  else if (want != 0 && want != s.dir && now - s.zeroSince > REVERSE_PAUSE_MS) { s.dir = want; s.zeroSince = now; }
  setDirPin(s.dirPin, s.dir < 0);
  float vS = (&s == &R) ? vStartR : vStart;   // each side has its own start voltage
  float vPre = max(0.5f, vS - SOFT_START_V);
  float top = rcDriving ? rcTop : vMax;
  // any speed above zero sits AT or above the start voltage; only the first 3 % of the ramp eases up from vPre
  const float SOFT_ZONE = 0.03f;
  float vRun = vS + s.mag * (top - vS);
  if (s.mag < 0.0005f) s.volts = 0;
  else if (s.mag < SOFT_ZONE) s.volts = vPre + (s.mag / SOFT_ZONE) * (vS + SOFT_ZONE * (top - vS) - vPre);
  else s.volts = vRun;
  if (calMode && !timedOut) s.volts = ((calMode == 1) == (&s == &L)) ? calV : 0;
  dacWrite(s.spdPin, (int)(constrain(s.volts, 0.0f, V_MAX) / 3.3f * 255.0f + 0.5f));
}

// ---------- serial line input (echoes, '*' for secrets) ----------
String readLine(bool secret, uint32_t timeoutMs = 0) {
  String s; uint32_t t0 = millis();
  while (true) {
    if (timeoutMs && millis() - t0 > timeoutMs) return String("\x01");  // timeout marker
    if (!Serial.available()) { delay(5); continue; }
    char c = Serial.read();
    if (c == '\r' || c == '\n') { if (s.length() || !secret) { Serial.println(); return s; } else continue; }
    if ((c == 8 || c == 127) && s.length()) { s.remove(s.length() - 1); Serial.print("\b \b"); continue; }
    if (c >= 32) { s += c; Serial.print(secret ? '*' : c); }
  }
}

void askWifi() {
  Serial.println("\n=== Wi-Fi setup ===");
  String oldSsid = prefs.getString("ssid", "Honsel_Crew");
  Serial.printf("Wi-Fi name [%s]: ", oldSsid.c_str());
  String ssid = readLine(false); ssid.trim();
  if (ssid.length() == 0) ssid = oldSsid;
  Serial.print("Wi-Fi password: ");
  String pass = readLine(true);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  Serial.println("Saved. Connecting...");
}

// ---------- web page ----------
const char PAGE[] PROGMEM = R"HTML(<!doctype html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1,user-scalable=no">
<title>eksi6 bench test</title>
<style>
body{font-family:system-ui,sans-serif;background:#2b2d31;color:#eee;margin:0;padding:12px;user-select:none;-webkit-user-select:none;max-width:520px}
h1{font-size:20px;margin:0 0 8px;color:#ff8a1f}
.card{background:#3a3d43;border-radius:12px;padding:12px;margin-bottom:12px}
.row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
button{font-size:18px;padding:12px 14px;border:0;border-radius:10px;background:#555a62;color:#fff;touch-action:none}
button.on{background:#ff8a1f;color:#000}
#stop{width:100%;font-size:28px;padding:20px;background:#d22;font-weight:bold}
.pad{display:grid;grid-template-columns:repeat(3,1fr);gap:8px;margin:8px 0}
.pad button{height:86px;font-size:34px}
.pad #c{background:#d22;font-size:18px}
label{display:block;margin-top:8px}
input[type=range]{width:100%}
.big{font-size:24px;font-weight:bold;color:#ff8a1f}
.small{font-size:13px;color:#aaa}
</style></head><body>
<h1>eksi6 bench test &middot; <span id="link">connecting...</span></h1>
<button id="stop">STOP</button>
<div class="small" style="margin:4px 0 10px">STOP cuts power at once (wheels roll out). Releasing an arrow slows down gently.</div>

<div class="card">
 <label>Speed: <b id="spv">15</b> %<input type="range" id="sp" min="5" max="100" step="5" value="15"></label>
 <label>Safety limit (nothing goes faster, turns included): <b id="mxv"></b> %<input type="range" id="mx" min="10" max="100" step="5"></label>
 <div class="pad">
  <button data-l="0" data-r="1">&#8598;</button><button data-l="1" data-r="1">&#8593;</button><button data-l="1" data-r="0">&#8599;</button>
  <button data-l="-1" data-r="1">&#8634;</button><button id="c">STOP</button><button data-l="1" data-r="-1">&#8635;</button>
  <button data-l="0" data-r="-1">&#8601;</button><button data-l="-1" data-r="-1">&#8595;</button><button data-l="-1" data-r="0">&#8600;</button>
 </div>
 <div class="small">Hold an arrow to drive, release to stop. Diagonals: inner side stands still. &#8634;/&#8635;: one side forward, other side backwards (or standing still while reverse is not wired).</div>
 <label style="margin-top:10px"><input type="checkbox" id="rev"> Reverse wires are connected (dark blue wires). Off = backward commands just stop that side.</label>
 <div class="small" style="margin-top:8px">Fix-ups if a test shows wrong behaviour:</div>
 <label><input type="checkbox" id="swap"> Swap sides (left arrow moves the right wheels)</label>
 <label><input type="checkbox" id="invL"> Invert left (left wheels go back on &#8593;)</label>
 <label><input type="checkbox" id="invR"> Invert right (right wheels go back on &#8593;)</label>
 <div class="row" style="margin-top:8px">
  <div style="flex:1">Left <div class="big" id="ol">0.00 V</div><div class="small" id="pl">reverse pin: off</div></div>
  <div style="flex:1">Right <div class="big" id="or">0.00 V</div><div class="small" id="pr">reverse pin: off</div></div>
 </div>
</div>

<div class="card">
 <b>Tuning</b> &nbsp;<button id="kmh" style="font-size:14px;padding:6px 10px">km/h check</button> <span class="small" id="kpvv"></span> &nbsp;<a href="/trace.csv" style="color:#ff8a1f">Download last 90 s (trace for Claude)</a>
 <label>Start voltage LEFT (1·2·3): <b id="vsv"></b> V<input type="range" id="vs" min="0.8" max="2.5" step="0.02"></label>
 <label>Start voltage RIGHT (4·5·6): <b id="vsrv"></b> V<input type="range" id="vsr" min="0.8" max="2.5" step="0.02"></label>
 <label>Voltage at 100 % speed: <b id="vmv"></b> V<input type="range" id="vm" min="1.0" max="3.2" step="0.05"></label>
 <label>Ramp time 0 &rarr; full: <b id="rtv"></b> s<input type="range" id="rt" min="3" max="30" step="1"></label>
 <label>Turn power (&#8634; &#8635; and diagonals): <b id="tpv"></b> %<input type="range" id="tp" min="10" max="100" step="5"></label>
 <label>Straight-line trim: <b id="balv"></b> <span class="small">(drifts to the left &rarr; move right, and the other way round)</span><input type="range" id="bal" min="-20" max="20" step="1"></label>
 <div class="row" style="margin-top:10px">
  <button id="cal">Hold: find start LEFT</button><button id="calr">Hold: find start RIGHT</button>
  <span class="small">Hold one; only that side's voltage climbs slowly from 0.9 V. Release the moment its wheels start turning &rarr; that becomes its start voltage. Do both, so both sides start together.</span>
 </div>
 <div class="row" style="margin-top:8px"><button id="bk">Brake line</button><span class="small">(only once the brake wire is built)</span></div>
</div>

<div class="card">
 <b>System</b>
 <table class="small" id="sys" style="width:100%;margin-top:6px;color:#ddd"></table>
</div>

<div class="card">
 <b>Firmware</b> <span class="small" id="fwv"></span>
 <div class="row" style="margin-top:8px">
  <button id="chk">Check for update</button><button id="upd" style="display:none">Install update</button>
 </div>
 <div class="small" id="fwmsg"></div>
</div>

<script>
const $=id=>document.getElementById(id);
let st={vs:1.60,vsr:1.60,vm:1.85,rt:15,sp:15,tp:35,bal:0,mx:35,kpv:9.6,rev:true,swap:false,invL:false,invR:false};
try{Object.assign(st,JSON.parse(localStorage.getItem('eksi6v4')||'{}'));}catch(e){}
if(st.mx===undefined)st.mx=35;if(st.kpv===undefined)st.kpv=9.6;if(st.vsr===undefined)st.vsr=st.vs;if(st.tp===undefined)st.tp=45;if(st.bal===undefined)st.bal=0;
let l=0,r=0,brk=0,cal=0,lastCalV=0;
function save(){try{localStorage.setItem('eksi6v4',JSON.stringify(st));}catch(e){}}
function show(){for(const k of['vs','vsr','vm','rt','sp','tp','bal','mx']){$(k).value=st[k];}
 $('kpvv').textContent=(+st.kpv).toFixed(1)+' km/h per volt';
 $('mxv').textContent=st.mx;
 $('vsrv').textContent=(+st.vsr).toFixed(2);$('tpv').textContent=st.tp;$('balv').textContent=(st.bal>0?'+':'')+st.bal+' %';
 $('vsv').textContent=(+st.vs).toFixed(2);$('vmv').textContent=(+st.vm).toFixed(2);$('rtv').textContent=st.rt;$('spv').textContent=st.sp;}
for(const k of['vs','vsr','vm','rt','sp','tp','bal','mx'])$(k).oninput=e=>{st[k]=parseFloat(e.target.value);const hi=Math.max(st.vs,st.vsr);if(st.vm<hi+0.1)st.vm=+(hi+0.1).toFixed(2);show();save();};
for(const k of['rev','swap','invL','invR']){$(k).checked=!!st[k];$(k).onchange=e=>{st[k]=e.target.checked;save();stopAll();};}
show();
function estop(){l=0;r=0;cal=0;if(ws&&ws.readyState===1)ws.send('X');stopAll();}
function stopAll(){l=0;r=0;cal=0;document.querySelectorAll('button.on').forEach(b=>{if(b.id!=='bk')b.classList.remove('on')});send();}
$('stop').onpointerdown=estop;$('c').onpointerdown=estop;
document.querySelectorAll('.pad button[data-l]').forEach(b=>{
 b.onpointerdown=e=>{e.preventDefault();b.setPointerCapture(e.pointerId);const turn=(+b.dataset.l)!==(+b.dataset.r);const k=(turn?Math.max(st.tp,st.sp):st.sp)/100;l=+b.dataset.l*k;r=+b.dataset.r*k;
  const tr=st.bal/100;l*=1+tr;r*=1-tr;l=Math.max(-1,Math.min(1,l));r=Math.max(-1,Math.min(1,r));if(st.swap){const t=l;l=r;r=t;}if(st.invL)l=-l;if(st.invR)r=-r;if(!st.rev){l=Math.max(0,l);r=Math.max(0,r);}b.classList.add('on');send();};
 const up=()=>{l=0;r=0;b.classList.remove('on');send();};b.onpointerup=up;b.onpointercancel=up;});
for(const [id,mode,key] of [['cal',1,'vs'],['calr',2,'vsr']]){const cb=$(id);
 cb.onpointerdown=e=>{e.preventDefault();cb.setPointerCapture(e.pointerId);l=0;r=0;cal=mode;lastCalV=0;cb.classList.add('on');send();};
 const cup=()=>{if(cal!==mode)return;cal=0;cb.classList.remove('on');if(lastCalV>0.9){st[key]=+Math.max(0.8,lastCalV-0.04).toFixed(2);const hi=Math.max(st.vs,st.vsr);if(st.vm<hi+0.1)st.vm=+(hi+0.3).toFixed(2);show();save();}send();};
 cb.onpointerup=cup;cb.onpointercancel=cup;}
$('bk').onclick=()=>{brk=brk?0:1;$('bk').classList.toggle('on',!!brk);send();};
let ws=null,lastRx=0,viewOnly=false,rcOn=false;
function connect(){
 try{ws=new WebSocket('ws://'+location.host+'/ws');}catch(e){setTimeout(connect,1000);return;}
 ws.onmessage=e=>{const a=e.data.split(' ');if(a[0]!=='S')return;lastRx=Date.now();viewOnly=(a[5]==='V');rcOn=(a[5]==='RC');
  const lv=+a[1],rv=+a[2];$('ol').textContent=(+a[3]<0?'R ':'')+lv.toFixed(2)+' V';$('or').textContent=(+a[4]<0?'R ':'')+rv.toFixed(2)+' V';
  if(cal)lastCalV=(cal===2?rv:lv);
  $('pl').textContent='reverse pin (screw GND#2): '+(+a[3]<0?'ON 3.3 V':'off 0 V');$('pr').textContent='reverse pin (screw P13): '+(+a[4]<0?'ON 3.3 V':'off 0 V');};
 ws.onclose=()=>{ws=null;setTimeout(connect,700);};
 ws.onerror=()=>{try{ws.close();}catch(e){}};
}
connect();
function send(){
 if(document.hidden)return;   // a tab in the background sends nothing at all
 if(!ws||ws.readyState!==1)return;
 if(ws.bufferedAmount>256)return;   // link is congested: skip, don't pile up
 ws.send(`C ${l.toFixed(3)} ${r.toFixed(3)} ${st.vs} ${st.vm} ${st.rt} ${brk} ${cal} ${st.rev?1:0} ${st.vsr} ${st.mx/100} ${st.kpv}`);
}
setInterval(send,100);
setInterval(()=>{const ok=Date.now()-lastRx<700;$('link').textContent=!ok?'NO LINK':(rcOn?'REMOTE (HOTRC) is driving':(viewOnly?'WAIT - another page is driving right now':'connected'));$('link').style.color=!ok?'#f55':((viewOnly||rcOn)?'#fc3':'#6d6');},250);
async function fw(){try{const j=await(await fetch('/fw',{cache:'no-store'})).json();$('fwv').textContent='build '+j.cur+(j.busy?' - updating...':'');return j;}catch(e){}}
fw();
async function sys(){try{const j=await(await fetch('/info',{cache:'no-store'})).json();
 const up=j.up, h=Math.floor(up/3600), m=Math.floor(up/60)%60, s2=up%60;
 const rows=[['IP address',j.ip+' &nbsp;·&nbsp; direct: 192.168.4.1 (Wi-Fi "eksi6")'],['Wi-Fi',j.ssid+' ('+j.rssi+' dBm)'],['Name','http://eksi6.local'],['MAC',j.mac],
  ['Uptime',h+'h '+m+'m '+s2+'s'],['CPU',j.chip+' rev '+j.rev+', '+j.cores+' cores @ '+j.mhz+' MHz'],
  ['CPU temperature',j.temp.toFixed(1)+' °C'],['Free RAM',(j.heap/1024).toFixed(1)+' kB of '+(j.heapSize/1024).toFixed(0)+' kB (lowest '+(j.heapMin/1024).toFixed(1)+' kB)'],
  ['Flash',(j.flash/1048576).toFixed(0)+' MB, firmware '+(j.sketch/1024).toFixed(0)+' kB, room for update '+(j.sketchFree/1024).toFixed(0)+' kB'],
  ['Remote (HOTRC)',j.rc+' &nbsp;<span style="color:#888">CH '+j.ch.join(' / ')+'</span>'],['Last reset',j.reset+' (boot #'+j.boots+')'],['Event log','<a href="/log" style="color:#ff8a1f">open</a>'],['Link',(j.lto?'<b style="color:#f88">':'')+j.lto+' timeouts'+(j.lto?'</b>':'')+', slowest '+j.gap+' ms, Wi-Fi drops '+j.drops],['Build',j.build]];
 $('sys').innerHTML=rows.map(r=>'<tr><td style="padding:2px 8px 2px 0;color:#aaa">'+r[0]+'</td><td>'+r[1]+'</td></tr>').join('');
}catch(e){}}
sys();setInterval(sys,3000);
$('chk').onclick=async()=>{$('fwmsg').textContent='Asking GitHub...';
 try{await fetch('/fw?check=1',{cache:'no-store'});let j;
  for(let i=0;i<30;i++){await new Promise(r=>setTimeout(r,500));j=await(await fetch('/fw',{cache:'no-store'})).json();if(j.latest!==-3)break;}
  if(j.latest<0){$('fwmsg').textContent='Could not reach GitHub.';return;}
  $('fwmsg').textContent=`Installed: build ${j.cur}.  Newest on GitHub: build ${j.latest}.`;
  $('upd').style.display='inline-block';$('upd').textContent=j.latest>j.cur?'Install build '+j.latest:'Reinstall build '+j.latest;
 }catch(e){$('fwmsg').textContent='No answer from the ESP.';}};
$('upd').onclick=async()=>{if(!confirm('Motors will stop. Download and install the newest firmware?'))return;
 stopAll();await fetch('/fw?go=1',{cache:'no-store'});
 $('fwmsg').textContent='Downloading and installing... the page reloads itself in about 60 s. Do not switch the ESP off.';
 let t=0;const iv=setInterval(async()=>{t++;try{const r=await fetch('/fw',{cache:'no-store'});if(r.ok&&t>8){const j=await r.json();if(!j.busy){clearInterval(iv);location.reload();}}}catch(e){}
  if(t>60){clearInterval(iv);$('fwmsg').textContent='Taking long - reload the page by hand.';}},2000);};
$('kmh').onclick=()=>{const v=parseFloat($('ol').textContent.replace('R ',''));
 const volts=parseFloat(prompt('LEFT voltage shown while the wheels turned steadily (V):', v>0?v.toFixed(2):''));
 const turns=parseFloat(prompt('Wheel turns counted in 10 seconds at that voltage:',''));
 if(!(volts>st.vs)||!(turns>0)){alert('Not saved: voltage must be above the start voltage and turns above 0.');return;}
 const kmh=turns/10*0.518*3.6; st.kpv=+(kmh/(volts-st.vs)).toFixed(2); save(); show();
 alert('That is '+kmh.toFixed(2)+' km/h. Saved: '+st.kpv+' km/h per volt. The remote now limits turtle to 1 km/h and rabbit to 3 km/h.');};
document.addEventListener('visibilitychange',()=>{if(document.hidden){l=0;r=0;cal=0;try{if(ws&&ws.readyState===1)ws.send('X');}catch(e){}stopAll();}});
</script></body></html>)HTML";

// WebSocket command: "C l r vs vm rt brake cal rev"  -> reply "S lV rV dirL dirR"
// While one page is MOVING the robot, other pages are ignored (their idle "stand still" messages used to
// interfere). As soon as nobody moves, any page can drive. STOP (X) from ANY page always works.
volatile uint32_t driverId = 0, driverSeen = 0;
volatile bool driverMoving = false;   // a page that is standing still can be taken over by one that wants to move
void onWsCommand(AsyncWebSocketClient *c, char *msg) {
  if (msg[0] == 'X') {   // STOP button: cut the throttle at once (wheels coast), no ramp
    L.target = R.target = 0; L.mag = R.mag = 0; L.rate = R.rate = 0;
    lastBeat = millis(); return;
  }
  float l, r, vs, vm, rt, vsr; int b, cal, rev;
  int n = sscanf(msg, "C %f %f %f %f %f %d %d %d %f", &l, &r, &vs, &vm, &rt, &b, &cal, &rev, &vsr);
  if (n < 8) return;
  float cap = maxFrac, kpv = kmhPerVolt;
  if (n < 9) vsr = vs;
  sscanf(msg, "C %*f %*f %*f %*f %*f %*d %*d %*d %*f %f %f", &cap, &kpv);
  setCfg(maxFrac, constrain(cap, 0.05f, 1.0f));
  setCfg(kmhPerVolt, constrain(kpv, 1.0f, 40.0f));
  uint32_t nowMs = millis();
  bool moving = fabsf(l) > 0.001f || fabsf(r) > 0.001f || cal;
  bool driverAlive = driverId && nowMs - driverSeen < HEARTBEAT_TIMEOUT_MS;
  if (rcDriving || (driverAlive && driverMoving && c->id() != driverId)) {   // remote or another page is driving: ignore
    char o[48]; snprintf(o, sizeof o, "S %.2f %.2f %d %d %s", L.volts, R.volts, L.dir, R.dir, rcDriving ? "RC" : "V");
    if (c->canSend()) c->text(o);
    return;
  }
  driverId = c->id();
  driverSeen = nowMs;
  driverMoving = moving;
  L.target = constrain(l, -maxFrac, maxFrac);
  R.target = constrain(r, -maxFrac, maxFrac);
  if (!rev) { L.target = max(L.target, 0.0f); R.target = max(R.target, 0.0f); }
  setCfg(vStart, constrain(vs, 0.5f, 2.8f));
  setCfg(vStartR, constrain(vsr, 0.5f, 2.8f));
  setCfg(vMax, constrain(vm, max(vStart, vStartR), V_MAX));
  setCfg(rampSec, constrain(rt, 2.0f, 30.0f));
  brake = b == 1;
  if (cal && !calMode) calV = CAL_V0;
  calMode = (cal == 1 || cal == 2) ? cal : 0;
  uint32_t now = millis(), gap = now - lastBeat;
  if (!timedOut && gap > maxGapMs) maxGapMs = gap;
  if (!timedOut && gap > gapWin) gapWin = gap;
  lastBeat = now;
  char out[48];
  snprintf(out, sizeof out, "S %.2f %.2f %d %d", L.volts, R.volts, L.dir, R.dir);
  if (c->canSend()) c->text(out);
}

void onWsEvent(AsyncWebSocket *server, AsyncWebSocketClient *c, AwsEventType type, void *arg, uint8_t *data, size_t len) {
  if (type == WS_EVT_DATA) {
    AwsFrameInfo *info = (AwsFrameInfo *)arg;
    if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT && len < 120) {
      char msg[128]; memcpy(msg, data, len); msg[len] = 0;
      onWsCommand(c, msg);
    }
  } else if (type == WS_EVT_CONNECT) {
    if (ws.count() > 4) c->close();   // a handful of pages at most
  }
}

// ---------- system info ----------
const char *resetName() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "software (update / restart)";
    case ESP_RST_PANIC: return "crash";
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "brown-out (power dipped!)";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    case ESP_RST_EXT: return "reset button";
    default: return "other";
  }
}

void handleInfo(AsyncWebServerRequest *req) {
  bool ap = (WiFi.status() != WL_CONNECTED);
  String ip = ap ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  String ssid = ap ? String("(home Wi-Fi not connected)") : WiFi.SSID();
  char buf[640];
  snprintf(buf, sizeof buf,
    "{\"ip\":\"%s\",\"ssid\":\"%s\",\"rssi\":%d,\"mac\":\"%s\",\"up\":%lu,"
    "\"chip\":\"%s\",\"rev\":%d,\"cores\":%d,\"mhz\":%lu,\"temp\":%.1f,"
    "\"heap\":%lu,\"heapSize\":%lu,\"heapMin\":%lu,"
    "\"flash\":%lu,\"sketch\":%lu,\"sketchFree\":%lu,\"reset\":\"%s\",\"build\":%d,"
    "\"lto\":%lu,\"gap\":%lu,\"drops\":%lu,\"boots\":%lu,"
    "\"rc\":\"%s\",\"ch\":[%lu,%lu,%lu,%lu],\"kpv\":%.2f}",
    ip.c_str(), ssid.c_str(), ap ? 0 : WiFi.RSSI(), WiFi.macAddress().c_str(), millis() / 1000,
    ESP.getChipModel(), ESP.getChipRevision(), ESP.getChipCores(), (unsigned long)ESP.getCpuFreqMHz(), temperatureRead(),
    (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getHeapSize(), (unsigned long)ESP.getMinFreeHeap(),
    (unsigned long)ESP.getFlashChipSize(), (unsigned long)ESP.getSketchSize(), (unsigned long)ESP.getFreeSketchSpace(),
    resetName(), FW_BUILD, (unsigned long)linkTimeouts, (unsigned long)maxGapMs, (unsigned long)wifiDrops, (unsigned long)bootCount,
    !rcSignal ? "no signal" : (!rcArmed ? "signal, not armed" : (rcDriving ? (rcRabbit ? "DRIVING (rabbit 3 km/h)" : "DRIVING (turtle 1 km/h)") : (rcRabbit ? "armed, rabbit 3 km/h" : "armed, turtle 1 km/h"))),
    (unsigned long)rcWidth[0], (unsigned long)rcWidth[1], (unsigned long)rcWidth[2], (unsigned long)rcWidth[3], kmhPerVolt);
  req->send(200, "application/json", buf);
}

// ---------- update from GitHub ----------
volatile bool ghUpdateRequested = false;

long fetchLatestBuildInner();
long fetchLatestBuild() {
  wdtPause();                         // GitHub can take several seconds
  long v = fetchLatestBuildInner();
  esp_task_wdt_add(NULL);
  return v;
}

long fetchLatestBuildInner() {
  WiFiClientSecure c; c.setInsecure();          // TODO: pin GitHub's root certificate
  HTTPClient h;
  h.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  h.setTimeout(8000);
  if (!h.begin(c, VER_URL)) return -1;
  int code = h.GET();
  long v = (code == 200) ? h.getString().toInt() : -1;
  h.end();
  return v;
}

void handleFw(AsyncWebServerRequest *req) {
  if (req->hasParam("check")) { latestBuild = -3; checkRequested = true; }   // done in loop(), never here
  if (req->hasParam("go")) { motorsOff(); otaBusy = true; ghUpdateRequested = true; }
  char buf[80];
  snprintf(buf, sizeof buf, "{\"cur\":%d,\"latest\":%ld,\"busy\":%d}", FW_BUILD, (long)latestBuild, otaBusy ? 1 : 0);
  req->send(200, "application/json", buf);
}

void runGithubUpdate() {
  logEvent("update from GitHub started");
  wdtPause();
  Serial.println("Update from GitHub: downloading...");
  WiFiClientSecure c; c.setInsecure();
  httpUpdate.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  httpUpdate.rebootOnUpdate(true);
  httpUpdate.onProgress([](int a, int b) { Serial.printf("GitHub update %d%%\r", b ? a * 100 / b : 0); });
  t_httpUpdate_return r = httpUpdate.update(c, FW_URL);
  if (r == HTTP_UPDATE_FAILED)
    Serial.printf("GitHub update FAILED: %s\n", httpUpdate.getLastErrorString().c_str());
  otaBusy = false;   // only reached when it failed (success reboots)
}

void setup() {
  Serial.begin(115200);
  setDirPin(L.dirPin, false); setDirPin(R.dirPin, false);
  pinMode(PIN_BRAKE, OUTPUT); digitalWrite(PIN_BRAKE, LOW);
  dacWrite(L.spdPin, 0); dacWrite(R.spdPin, 0);
  delay(500);

  prefs.begin("eksi6", false);
  loadCfg();
  rcBegin();
  bootCount = prefs.getUInt("boots", 0) + 1; prefs.putUInt("boots", bootCount);
  Serial.printf("\n\neksi6 Wi-Fi bench test - build %d\n", FW_BUILD);
  if (prefs.getString("pass", "").length() == 0 && prefs.getString("ssid", "").length() == 0) {
    askWifi();
  } else {
    Serial.printf("Saved Wi-Fi: %s.  Type  w  + Enter within 5 s to change it...\n",
                  prefs.getString("ssid").c_str());
    String in = readLine(false, 5000);
    in.trim();
    if (in == "w" || in == "W") askWifi();
  }

  WiFi.mode(WIFI_AP_STA);       // home Wi-Fi + own direct network at the same time
  WiFi.softAP(AP_SSID, AP_PASS);
  WiFi.setTxPower(WIFI_POWER_19_5dBm);   // maximum transmit power
  WiFi.setHostname("eksi6");
  WiFi.setSleep(false);          // no modem sleep: much lower and steadier latency
  WiFi.setAutoReconnect(true);
  wifiSsid = prefs.getString("ssid"); wifiPass = prefs.getString("pass");
  WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
  Serial.print("Connecting");
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) { delay(500); Serial.print('.'); }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("Connected to %s\n", WiFi.SSID().c_str());
    Serial.printf(">>> Open  http://%s  (or http://eksi6.local)\n", WiFi.localIP().toString().c_str());
  }
  Serial.printf(">>> Direct: join Wi-Fi \"%s\" (password %s) and open http://%s\n", AP_SSID, AP_PASS, WiFi.softAPIP().toString().c_str());
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Could not connect (wrong password? 5 GHz only?). Press RESET and type w to retry.");
    Serial.println("Home Wi-Fi not found yet - keeps trying in the background.");
  }

  trace = (Tr *)calloc(TRN, sizeof(Tr));
  ws.onEvent(onWsEvent);
  server.addHandler(&ws);
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *r) { r->send(200, "text/html", PAGE); });
  server.on("/fw", HTTP_GET, handleFw);
  server.on("/info", HTTP_GET, handleInfo);
  // Streamed in small chunks: no big memory block needed (a 45 kB String failed on a fragmented heap)
  server.on("/trace.csv", HTTP_GET, [](AsyncWebServerRequest *r) {
    auto pos = std::make_shared<int>(-1);
    int cnt = trCount, head = trHead;
    AsyncWebServerResponse *res = r->beginChunkedResponse("text/csv",
      [pos, cnt, head](uint8_t *buf, size_t maxLen, size_t) -> size_t {
        size_t n = 0;
        if (*pos == -1) {
          const char *h = "t_s,target_L,target_R,speed_L,speed_R,volt_L,volt_R,rev_L,rev_R,ms_since_cmd,link\n";
          size_t hl = strlen(h); if (hl > maxLen) return 0;
          memcpy(buf, h, hl); *pos = 0; return hl;
        }
        char line[100];
        while (trace && *pos < cnt) {
          Tr &e = trace[(head - cnt + *pos + TRN) % TRN];
          int len = snprintf(line, sizeof line, "%.1f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%d,%u,%u\n", e.ms / 1000.0f,
                   e.tL / 1000.0f, e.tR / 1000.0f, e.mL / 1000.0f, e.mR / 1000.0f, e.vL / 1000.0f, e.vR / 1000.0f,
                   e.dL < 0, e.dR < 0, e.gap, e.link);
          if (n + len > maxLen) break;
          memcpy(buf + n, line, len); n += len; (*pos)++;
        }
        return n;   // 0 = done
      });
    res->addHeader("Content-Disposition", "attachment; filename=eksi6-trace.csv");
    r->send(res);
  });
  server.on("/log", HTTP_GET, [](AsyncWebServerRequest *r) {
    String out = "eksi6 event log (seconds since start)\n";
    for (int i = 0; i < evCount; i++) { Ev &e = evLog[(evHead - evCount + i + 24) % 24]; out += String(e.t) + " s  " + e.msg + "\n"; }
    r->send(200, "text/plain", out);
  });
  server.on("/update", HTTP_GET, [](AsyncWebServerRequest *r) {
    if (!r->authenticate(OTA_USER, OTA_PASS)) return r->requestAuthentication();
    r->send(200, "text/html", UPDATE_PAGE);
  });
  server.on("/update", HTTP_POST, [](AsyncWebServerRequest *r) {
    if (!r->authenticate(OTA_USER, OTA_PASS)) return r->requestAuthentication();
    bool ok = !Update.hasError();
    r->send(ok ? 200 : 500, "text/plain", ok ? "Update OK" : "Update FAILED");
    if (ok) restartRequested = true; else otaBusy = false;
  }, [](AsyncWebServerRequest *r, String filename, size_t index, uint8_t *data, size_t len, bool final) {
    if (!r->authenticate(OTA_USER, OTA_PASS)) return;
    if (index == 0) { motorsOff(); otaBusy = true; Update.begin(UPDATE_SIZE_UNKNOWN); }
    if (len) Update.write(data, len);
    if (final) { if (!Update.end(true)) Update.printError(Serial); }
  });
  server.begin();

  ArduinoOTA.setHostname("eksi6");
  ArduinoOTA.setPassword(OTA_PASS);
  ArduinoOTA.onStart([]() { motorsOff(); otaBusy = true; wdtPause(); Serial.println("OTA update started - motors off"); });
  ArduinoOTA.onEnd([]() { Serial.println("\nOTA done, restarting"); });
  ArduinoOTA.onProgress([](unsigned int a, unsigned int b) { Serial.printf("OTA %u%%\r", a * 100 / b); });
  ArduinoOTA.onError([](ota_error_t e) { Serial.printf("OTA error %u\n", e); otaBusy = false; });
  ArduinoOTA.begin();
  udp.begin(TELEMETRY_PORT);

  esp_task_wdt_config_t wcfg = { .timeout_ms = WDT_TIMEOUT_MS, .idle_core_mask = 0, .trigger_panic = true };
  if (esp_task_wdt_reconfigure(&wcfg) != ESP_OK) esp_task_wdt_init(&wcfg);
  esp_task_wdt_add(NULL);

  logEvent("boot #%lu, reset: %s", (unsigned long)bootCount, resetName());
  lastLoop = millis();
}

// Wi-Fi watchdog: re-join after 10 s down, full restart after 90 s down
void wifiSupervisor(uint32_t now) {
  if (!(WiFi.getMode() & WIFI_STA) || wifiSsid.length() == 0) return;
  static uint32_t downSince = 0, lastTry = 0;
  static bool wasUp = false;
  bool up = WiFi.status() == WL_CONNECTED;
  if (up) {
    if (!wasUp) {
      logEvent("Wi-Fi up %s %d dBm", WiFi.localIP().toString().c_str(), WiFi.RSSI());
      MDNS.end(); MDNS.begin("eksi6"); MDNS.enableArduino(3232, true);   // keep eksi6.local working
    }
    downSince = 0; wasUp = true; return;
  }
  if (wasUp) { wasUp = false; wifiDrops++; logEvent("Wi-Fi lost"); }
  if (!downSince) downSince = now;
  if (now - downSince > 10000 && now - lastTry > 10000) {
    lastTry = now; logEvent("Wi-Fi re-join");
    WiFi.disconnect(); WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
  }
  if (now - downSince > 90000) { logEvent("Wi-Fi dead 90 s -> restart"); delay(200); ESP.restart(); }
}

IPAddress laptopIp; uint32_t laptopSeen = 0;   // telemetry.py says hello -> we answer it directly (unicast is reliable, broadcast is not)
void pollLaptopHello() {
  int n = udp.parsePacket();
  if (n > 0) {
    char b[16]; int k = udp.read(b, sizeof b - 1); b[k > 0 ? k : 0] = 0;
    if (strncmp(b, "hello", 5) == 0) { laptopIp = udp.remoteIP(); laptopSeen = millis(); }
  }
}
IPAddress telemetryTarget() {
  if (laptopSeen && millis() - laptopSeen < 10000) return laptopIp;
  if (WiFi.status() == WL_CONNECTED) return WiFi.broadcastIP();
  return IPAddress(192, 168, 4, 255);
}

void sendEventUdp(const char *msg) {
  if (WiFi.status() != WL_CONNECTED && !(WiFi.getMode() & WIFI_AP)) return;
  char b[128]; snprintf(b, sizeof b, "{\"t\":\"ev\",\"up\":%lu,\"msg\":\"%s\"}", millis() / 1000, msg);
  udp.beginPacket(telemetryTarget(), TELEMETRY_PORT); udp.print(b); udp.endPacket();
}

void sendTelemetry(uint32_t now) {
  static uint32_t last = 0;
  if (now - last < 1000) return;
  last = now;
  char b[440];
  snprintf(b, sizeof b,
    "{\"t\":\"tel\",\"build\":%d,\"boot\":%lu,\"up\":%lu,\"ip\":\"%s\",\"rssi\":%d,"
    "\"heap\":%lu,\"minheap\":%lu,\"temp\":%.1f,\"page\":%d,\"gap\":%lu,\"lto\":%lu,\"drops\":%lu,"
    "\"l\":%.2f,\"r\":%.2f,\"dl\":%d,\"dr\":%d,\"reset\":\"%s\",\"ws\":%u,\"ap\":%u}",
    FW_BUILD, (unsigned long)bootCount, now / 1000, WiFi.localIP().toString().c_str(), WiFi.RSSI(),
    (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getMinFreeHeap(), temperatureRead(), timedOut ? 0 : 1,
    (unsigned long)gapWin, (unsigned long)linkTimeouts, (unsigned long)wifiDrops,
    L.volts, R.volts, L.dir, R.dir, resetName(), (unsigned)ws.count(), (unsigned)WiFi.softAPgetStationNum());
  gapWin = 0;
  udp.beginPacket(telemetryTarget(), TELEMETRY_PORT); udp.print(b); udp.endPacket();
}

void loop() {
  esp_task_wdt_reset();
  ArduinoOTA.handle();
  if (restartRequested) { logEvent("web update done -> restart"); delay(500); ESP.restart(); }
  if (ghUpdateRequested) { ghUpdateRequested = false; delay(300); runGithubUpdate(); }
  if (otaBusy) { motorsOff(); delay(5); return; }
  if (checkRequested) { checkRequested = false; motorsOff(); latestBuild = fetchLatestBuild(); }
  static uint32_t lastClean = 0;
  if (millis() - lastClean > 1000) { lastClean = millis(); ws.cleanupClients(4); }
  uint32_t now = millis();
  float dt = (now - lastLoop) / 1000.0f; lastLoop = now;
  bool wasTimedOut = timedOut;
  timedOut = (now - lastBeat > HEARTBEAT_TIMEOUT_MS);
  if (timedOut && !wasTimedOut && lastBeat != 0) linkTimeouts++;
  static uint32_t linkUpSince = 0;
  if (!timedOut && wasTimedOut) linkUpSince = now;
  if (timedOut && !wasTimedOut && lastBeat != 0 && now - linkUpSince > 3000)   // don't spam while flapping
    logEvent("page link lost (no command > %lu ms)", (unsigned long)HEARTBEAT_TIMEOUT_MS);
  wifiSupervisor(now);
  pollLaptopHello();
  sendTelemetry(now);
  if (timedOut) calMode = 0;
  if (calMode) calV = min(calV + CAL_RATE * dt, 2.8f);
  rcUpdate(now);
  saveCfgIfNeeded(now);
  updateSide(L, dt, now);
  updateSide(R, dt, now);
  static uint32_t lastTr = 0;
  if (trace && now - lastTr >= 100) {
    lastTr = now;
    Tr &e = trace[trHead];
    e.ms = now; e.tL = L.target * 1000; e.tR = R.target * 1000; e.mL = L.mag * 1000 * L.dir; e.mR = R.mag * 1000 * R.dir;
    e.vL = L.volts * 1000; e.vR = R.volts * 1000; e.dL = L.dir; e.dR = R.dir;
    uint32_t g = now - lastBeat; e.gap = g > 65000 ? 65000 : g; e.link = timedOut ? 0 : 1;
    trHead = (trHead + 1) % TRN; if (trCount < TRN) trCount++;
  }
  digitalWrite(PIN_BRAKE, brake ? HIGH : LOW);

  if (now - lastPrint > 500) {
    lastPrint = now;
    Serial.printf("L %s%.2f V  R %s%.2f V  start %.2f max %.2f ramp %.1fs %s%s%s\n",
                  L.dir < 0 ? "REV " : "", L.volts, R.dir < 0 ? "REV " : "", R.volts, vStart, vMax, rampSec,
                  timedOut ? "(no page)" : "page ok", calMode ? " FIND-START" : "", brake ? " BRAKE" : "");
  }
  delay(2);
}
