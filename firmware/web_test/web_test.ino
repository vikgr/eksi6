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
// SAFETY: wheels off the ground. The page must send a heartbeat every 200 ms;
// if it stops (tab closed, Wi-Fi lost, laptop asleep) both outputs ramp to 0 V
// within 0.5 s. Output voltage changes at most 1.5 V per second.

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>

// Same pins as the chassis firmware (green-board screws in brackets)
const int PIN_SPD_L = 25;   // left throttle  -> controllers 1,2,3 green wire  [P25]
const int PIN_SPD_R = 26;   // right throttle -> controllers 4,5,6 green wire  [P26]
const int PIN_DIR_L = 27;   // reverse switch left  (only once the transistor is built)
const int PIN_DIR_R = 14;   // reverse switch right (only once the transistor is built)
const int PIN_BRAKE = 23;   // brake line (only once the transistor is built)

const float V_MAX        = 3.20f;  // DAC limit
const float RAMP_V_PER_S = 1.5f;
const uint32_t HEARTBEAT_TIMEOUT_MS = 500;

Preferences prefs;
WebServer server(80);

float targetL = 0, targetR = 0, outL = 0, outR = 0;
bool revL = false, revR = false, brake = false;
uint32_t lastBeat = 0, lastLoop = 0, lastPrint = 0;
bool timedOut = true;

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
body{font-family:system-ui,sans-serif;background:#2b2d31;color:#eee;margin:0;padding:12px;user-select:none;-webkit-user-select:none}
h1{font-size:20px;margin:0 0 8px;color:#ff8a1f}
.card{background:#3a3d43;border-radius:12px;padding:12px;margin-bottom:12px}
.row{display:flex;gap:8px;align-items:center;flex-wrap:wrap}
button{font-size:18px;padding:14px 16px;border:0;border-radius:10px;background:#555a62;color:#fff;touch-action:none}
button.on{background:#ff8a1f;color:#000}
#stop{width:100%;font-size:28px;padding:22px;background:#d22;font-weight:bold}
.drive button{width:110px;height:70px}
input[type=range]{width:100%}
.big{font-size:26px;font-weight:bold;color:#ff8a1f}
.small{font-size:13px;color:#aaa}
#link{font-weight:bold}
</style></head><body>
<h1>eksi6 bench test &middot; <span id="link">connecting...</span></h1>
<button id="stop">STOP</button>

<div class="card">
 <div>Drive voltage: <span class="big" id="dv">1.20</span> V</div>
 <input type="range" id="drv" min="0" max="3.2" step="0.05" value="1.2">
 <div class="row">
  <button onclick="setDrv(0.8)">0.8</button><button onclick="setDrv(1.0)">1.0</button>
  <button onclick="setDrv(1.2)">1.2</button><button onclick="setDrv(1.5)">1.5</button>
  <button onclick="setDrv(2.0)">2.0</button><button onclick="setDrv(2.5)">2.5</button>
 </div>
 <div class="small">Hold a button below to drive. Release = stop (slow ramp down).</div>
 <div class="row drive" style="margin-top:8px">
  <button data-l="1" data-r="1">&#9650; both</button>
  <button data-l="1" data-r="0">LEFT only</button>
  <button data-l="0" data-r="1">RIGHT only</button>
 </div>
 <div class="row" style="margin-top:8px">
  <label><input type="checkbox" id="latch"> Latch (keep running without holding &mdash; for measuring with the multimeter)</label>
 </div>
</div>

<div class="card">
 <div class="row">
  <div style="flex:1">Left out <div class="big" id="ol">0.00 V</div></div>
  <div style="flex:1">Right out <div class="big" id="or">0.00 V</div></div>
 </div>
 <div class="small">This is what the ESP32 sends on P25 (left) and P26 (right). Measure it between the screw and GND.</div>
</div>

<div class="card">
 <div class="small">Only useful after the transistor switches are built:</div>
 <div class="row" style="margin-top:6px">
  <button id="rl">Reverse L</button><button id="rr">Reverse R</button><button id="bk">Brake</button>
 </div>
</div>

<script>
let drv=1.2, l=0, r=0, revL=0, revR=0, brk=0, ok=false;
const $=id=>document.getElementById(id);
function setDrv(v){drv=v;$('drv').value=v;$('dv').textContent=v.toFixed(2);}
$('drv').oninput=e=>setDrv(parseFloat(e.target.value));
function stopAll(){l=0;r=0;$('latch').checked=false;document.querySelectorAll('.drive button').forEach(b=>b.classList.remove('on'));send();}
$('stop').onpointerdown=stopAll;
document.querySelectorAll('.drive button').forEach(b=>{
  b.onpointerdown=e=>{e.preventDefault();b.setPointerCapture(e.pointerId);
    if($('latch').checked && b.classList.contains('on')){stopAll();return;}
    l=+b.dataset.l;r=+b.dataset.r;b.classList.add('on');send();};
  const up=()=>{if($('latch').checked)return;l=0;r=0;b.classList.remove('on');send();};
  b.onpointerup=up;b.onpointercancel=up;
});
function tog(id,key){$(id).onclick=()=>{window[key]=window[key]?0:1;$(id).classList.toggle('on',!!window[key]);send();};}
window.revL=0;window.revR=0;window.brk=0;tog('rl','revL');tog('rr','revR');tog('bk','brk');
async function send(){
  try{
    const q=`/set?l=${(l*drv).toFixed(2)}&r=${(r*drv).toFixed(2)}&rl=${window.revL}&rr=${window.revR}&b=${window.brk}`;
    const s=await (await fetch(q,{cache:'no-store'})).json();
    $('ol').textContent=s.l.toFixed(2)+' V';$('or').textContent=s.r.toFixed(2)+' V';
    $('link').textContent='connected';$('link').style.color='#6d6';
  }catch(e){$('link').textContent='NO LINK';$('link').style.color='#f55';}
}
setInterval(send,200);
document.addEventListener('visibilitychange',()=>{if(document.hidden)stopAll();});
</script></body></html>)HTML";

void handleSet() {
  float l = server.hasArg("l") ? server.arg("l").toFloat() : 0;
  float r = server.hasArg("r") ? server.arg("r").toFloat() : 0;
  targetL = constrain(l, 0.0f, V_MAX);
  targetR = constrain(r, 0.0f, V_MAX);
  revL  = server.arg("rl") == "1";
  revR  = server.arg("rr") == "1";
  brake = server.arg("b")  == "1";
  lastBeat = millis();
  char buf[64];
  snprintf(buf, sizeof buf, "{\"l\":%.2f,\"r\":%.2f}", outL, outR);
  server.send(200, "application/json", buf);
}

float ramp(float out, float target, float dt) {
  float step = RAMP_V_PER_S * dt;
  if (target > out) return min(target, out + step);
  return max(target, out - step);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_DIR_L, OUTPUT); pinMode(PIN_DIR_R, OUTPUT); pinMode(PIN_BRAKE, OUTPUT);
  digitalWrite(PIN_DIR_L, LOW); digitalWrite(PIN_DIR_R, LOW); digitalWrite(PIN_BRAKE, LOW);
  dacWrite(PIN_SPD_L, 0); dacWrite(PIN_SPD_R, 0);
  delay(500);

  prefs.begin("eksi6", false);
  Serial.println("\n\neksi6 Wi-Fi bench test");
  if (prefs.getString("pass", "").length() == 0 && prefs.getString("ssid", "").length() == 0) {
    askWifi();
  } else {
    Serial.printf("Saved Wi-Fi: %s.  Type  w  + Enter within 5 s to change it...\n",
                  prefs.getString("ssid").c_str());
    String in = readLine(false, 5000);
    in.trim();
    if (in == "w" || in == "W") askWifi();
  }

  WiFi.mode(WIFI_STA);
  WiFi.setHostname("eksi6");
  WiFi.begin(prefs.getString("ssid").c_str(), prefs.getString("pass").c_str());
  Serial.print("Connecting");
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) { delay(500); Serial.print('.'); }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("Connected to %s\n", WiFi.SSID().c_str());
    Serial.printf(">>> Open  http://%s  (or http://eksi6.local)\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.println("Could not connect (wrong password? 5 GHz only?). Press RESET and type w to retry.");
    Serial.println("Starting own network instead: name eksi6-test, password eksi6test");
    WiFi.mode(WIFI_AP);
    WiFi.softAP("eksi6-test", "eksi6test");
    Serial.printf(">>> Join it, then open  http://%s\n", WiFi.softAPIP().toString().c_str());
  }
  MDNS.begin("eksi6");

  server.on("/", []() { server.send_P(200, "text/html", PAGE); });
  server.on("/set", handleSet);
  server.begin();
  lastLoop = millis();
}

void loop() {
  server.handleClient();
  uint32_t now = millis();
  float dt = (now - lastLoop) / 1000.0f; lastLoop = now;

  timedOut = (now - lastBeat > HEARTBEAT_TIMEOUT_MS);
  float tl = timedOut ? 0 : targetL, tr = timedOut ? 0 : targetR;
  outL = ramp(outL, tl, dt);
  outR = ramp(outR, tr, dt);
  dacWrite(PIN_SPD_L, (int)(outL / 3.3f * 255.0f + 0.5f));
  dacWrite(PIN_SPD_R, (int)(outR / 3.3f * 255.0f + 0.5f));
  digitalWrite(PIN_DIR_L, revL && !timedOut ? HIGH : LOW);
  digitalWrite(PIN_DIR_R, revR && !timedOut ? HIGH : LOW);
  digitalWrite(PIN_BRAKE, brake || timedOut ? HIGH : LOW);

  if (now - lastPrint > 500) {
    lastPrint = now;
    Serial.printf("L %.2f V  R %.2f V  %s%s%s%s\n", outL, outR,
                  timedOut ? "(no page)" : "page ok", revL ? " revL" : "", revR ? " revR" : "", brake ? " BRAKE" : "");
  }
  delay(2);
}
