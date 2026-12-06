// eksi6 - 6x6 cargo platform - chassis firmware
// HOTRC DS-600 receiver (F-06A) -> ESP32 DevKit -> 6x BLDC hall controllers
// Left = controllers 1, 2, 3 (front -> rear), right = 4, 5, 6 (front -> rear).
// Skid steer: CH1 = steering wheel, CH2 = throttle trigger, CH3 = ARM switch/button, CH4 = turtle/rabbit.
// Speed out: ESP32 DAC (GPIO25 left, GPIO26 right) -> controller speed/VR/throttle input (0..3.3 V).
// DIR out:   GPIO27 left, GPIO14 right -> 2N7000 -> pulls the controllers' reverse wire (fine white) to GND.
// BRAKE out: GPIO23 -> 2N7000 -> pulls the low-level brake wire (fine white) of all 6 to GND = motor power off.
//
// Motion profile: S-curve (jerk-limited) acceleration and deceleration, the same in turtle and rabbit,
// so heavy loads start and stop smoothly. Speeds are in km/h; the throttle mapping is calibrated on stands.
//
// Battery: 2x (or 2x2) Makita / Milwaukee 18 V packs in series = 36 V. The packs have no reliable
// stand-alone low-voltage cutoff, so the ESP32 watches every pack: D36 = total, D39 = middle (dividers 100k/6.8k).
//
// Safety: wheels OFF the ground for the first runs.

#include <Arduino.h>

// ---------- pins ----------
const int PIN_CH1 = 34;   // steering   (input-only pin, fine)
const int PIN_CH2 = 35;   // throttle
const int PIN_CH3 = 32;   // arm switch
const int PIN_CH4 = 33;   // turtle / rabbit switch
const int PIN_SPD_L = 25; // DAC1
const int PIN_SPD_R = 26; // DAC2
const int PIN_DIR_L = 27;
const int PIN_DIR_R = 14;
const int PIN_BRAKE = 23;  // low-level brake of all 6 controllers (HIGH = brake / power cut); terminal "P23"
const int PIN_VBAT = 36;  // VP, divider from + bus (total voltage)
const int PIN_VMID = 39;  // VN, divider from the middle of string 1 (lower pack)

// ---------- speed modes ----------
const float KMH_TURTLE = 2.5f;
const float KMH_RABBIT = 5.0f;   // absolute maximum, never exceeded
const float WHEEL_DIAMETER_M = 0.165f;  // measured: ~16.5 cm (6.5" hoverboard wheel)
// Throttle (0..1 of usable DAC range) that gives KMH_RABBIT on the wheels. Calibrate on stands:
// 165 mm wheel: 2.5 km/h = 80 rpm (1.34 turns/s), 5 km/h = 161 rpm (2.68 turns/s).
const float OUT_AT_RABBIT = 0.30f;

// ---------- motion profile (smooth start / smooth stop) ----------
const float ACCEL_KMH_S   = 1.5f;  // max acceleration: 0 -> 5 km/h in ~3.8 s, 0 -> 2.5 km/h in ~2.1 s
const float DECEL_KMH_S   = 2.0f;  // max deceleration when releasing the trigger: 5 -> 0 in ~3.1 s, 2.5 -> 0 in ~1.8 s
const float JERK_KMH_S2   = 3.0f;  // how fast acceleration itself builds up (S-curve rounding)
const float FAILSAFE_DECEL_KMH_S = 5.0f; // signal lost / disarmed: 5 -> 0 in ~2.5 s (the e-stop cuts power instantly)

// ---------- throttle output ----------
const float V_START    = 0.80f; // throttle voltage where controllers start to turn (measure with a pot)
const float V_TOP      = 3.20f; // max DAC voltage
const float DEADBAND   = 0.10f; // stick/trigger centre deadband (DS-600 trigger rest wanders 1550..1580 us)
const float STEER_GAIN = 0.7f;  // how strong turning is
const bool  INVERT_L   = false; // flip if left side runs backwards
const bool  INVERT_R   = true;  // right side is mirrored, usually needs inverting
const uint32_t SIGNAL_TIMEOUT_MS = 100; // no pulses for this long = failsafe stop
const uint32_t REVERSE_PAUSE_MS  = 300; // wait at standstill before flipping DIR

// ---------- battery protection (per 18 V pack = 5 cells) ----------
const float DIV_RATIO     = (100.0f + 6.8f) / 6.8f; // 100k top, 6.8k bottom -> 42 V reads 2.67 V
const float PACK_WARN_V   = 16.0f;  // 3.2 V/cell: rabbit disabled, turtle only
const float PACK_CUT_V    = 15.0f;  // 3.0 V/cell: smooth stop, driving locked
const float PACK_RESUME_V = 15.8f;  // unlock only after recovery / pack swap
const float SENSE_MIN_V   = 20.0f;  // below this the dividers are missing (floating pins read noise) -> turtle only, warning
float vTotal = 0, vMid = 0, vPack1 = 0, vPack2 = 0;
bool battLow = true, battCut = false, battSense = false, midSense = false;

void readBattery() {
  float t = analogReadMilliVolts(PIN_VBAT) * DIV_RATIO / 1000.0f;
  float m = analogReadMilliVolts(PIN_VMID) * DIV_RATIO / 1000.0f;
  static bool first = true;
  if (first) { vTotal = t; vMid = m; first = false; }
  vTotal += 0.05f * (t - vTotal);    // smooth out motor noise
  vMid   += 0.05f * (m - vMid);
  battSense = vTotal > SENSE_MIN_V;
  midSense  = vMid > SENSE_MIN_V;
  if (!battSense) { battLow = true; battCut = false; return; }   // no sensing: allow turtle for bench tests
  vPack1 = midSense ? vMid : vTotal / 2;            // lower pack
  vPack2 = midSense ? vTotal - vMid : vTotal / 2;   // upper pack
  float pmin = min(vPack1, vPack2);
  if (pmin < PACK_CUT_V) battCut = true;
  else if (battCut && pmin > PACK_RESUME_V) battCut = false;
  battLow = pmin < PACK_WARN_V;
}

// ---------- RC input capture ----------
const int chPins[4] = {PIN_CH1, PIN_CH2, PIN_CH3, PIN_CH4};
volatile uint32_t riseUs[4]  = {0, 0, 0, 0};
volatile uint32_t widthUs[4] = {1500, 1500, 1000, 1000};
volatile uint32_t lastMs[4]  = {0, 0, 0, 0};

static inline void IRAM_ATTR handleCh(int i) {
  uint32_t t = micros();
  if (digitalRead(chPins[i])) {
    riseUs[i] = t;
  } else {
    uint32_t w = t - riseUs[i];
    if (w > 800 && w < 2200) { widthUs[i] = w; lastMs[i] = millis(); }
  }
}
void IRAM_ATTR isrCh0() { handleCh(0); }
void IRAM_ATTR isrCh1() { handleCh(1); }
void IRAM_ATTR isrCh2() { handleCh(2); }
void IRAM_ATTR isrCh3() { handleCh(3); }

// Stick centres are learned at start-up (transmitter on, wheel and trigger at rest),
// because the DS-600 does not rest at exactly 1500 us (measured: CH1 ~1531, CH2 ~1550).
float centre1 = 1500, centre2 = 1500;
bool centresLearned = false;

float norm(uint32_t w, float centre) {  // pulse -> -1..+1 around the learned centre
  float v = ((int)w - centre) / 500.0f;
  if (v > 1) v = 1; if (v < -1) v = -1;
  if (fabsf(v) < DEADBAND) return 0;
  return v;
}

// ---------- one side of the chassis (3 controllers in parallel) ----------
struct Side {
  int spdPin, dirPin; bool inv;
  float kmh = 0;            // commanded speed magnitude, km/h
  float acc = 0;            // current acceleration, km/h per s (signed)
  int8_t dirState = 1;      // +1 forward, -1 reverse
  uint32_t lastMoving = 0;
  float volts = 0;          // last voltage sent to the green throttle wire
};
Side L{PIN_SPD_L, PIN_DIR_L, INVERT_L};
Side R{PIN_SPD_R, PIN_DIR_R, INVERT_R};

void writeSide(Side &s) {
  bool rev = (s.dirState < 0) ^ s.inv;
  digitalWrite(s.dirPin, rev ? HIGH : LOW);   // HIGH -> transistor on -> DIR to GND
  float frac = s.kmh / KMH_RABBIT;            // 0..1 of top speed
  float v = (s.kmh < 0.05f) ? 0.0f : V_START + frac * OUT_AT_RABBIT * (V_TOP - V_START);
  s.volts = v;
  dacWrite(s.spdPin, (int)(v / 3.3f * 255.0f));
}

// S-curve: acceleration ramps up/down with limited jerk, and tapers off before the target,
// so there is no bump at the start, at the end, or when switching turtle <-> rabbit.
void profile(Side &s, float targetKmh, float maxAcc, float maxDec, float dt) {
  float err = targetKmh - s.kmh;
  float lim = (err >= 0) ? maxAcc : maxDec;
  float taper = sqrtf(2.0f * JERK_KMH_S2 * fabsf(err));   // ease into the target
  float accWanted = copysignf(min(lim, taper), err);
  float dj = JERK_KMH_S2 * dt;
  if (s.acc < accWanted) s.acc = min(accWanted, s.acc + dj);
  else                   s.acc = max(accWanted, s.acc - dj);
  float before = s.kmh;
  s.kmh += s.acc * dt;
  if ((before <= targetKmh && s.kmh > targetKmh) || (before >= targetKmh && s.kmh < targetKmh)) {
    s.kmh = targetKmh; s.acc = 0;            // arrived
  }
  if (s.kmh < 0) { s.kmh = 0; s.acc = 0; }
  if (s.kmh > KMH_RABBIT) s.kmh = KMH_RABBIT; // hard cap
}

void updateSide(Side &s, float targetKmh, float maxAcc, float maxDec, float dt) {
  uint32_t now = millis();
  int8_t want = (targetKmh > 0) - (targetKmh < 0);
  float tm = fabsf(targetKmh);
  if (want != 0 && want != s.dirState) {      // reversal: smooth stop, pause, then flip
    tm = 0;
    if (s.kmh == 0 && now - s.lastMoving >= REVERSE_PAUSE_MS) s.dirState = want;
  }
  profile(s, tm, maxAcc, maxDec, dt);
  if (s.kmh > 0) s.lastMoving = now;
  writeSide(s);
}

bool armed = false;

void setup() {
  Serial.begin(115200);
  pinMode(PIN_DIR_L, OUTPUT); pinMode(PIN_DIR_R, OUTPUT);
  pinMode(PIN_BRAKE, OUTPUT); digitalWrite(PIN_BRAKE, HIGH);   // start with motors locked out
  writeSide(L); writeSide(R);
  analogSetAttenuation(ADC_11db);
  for (int i = 0; i < 4; i++) pinMode(chPins[i], INPUT);
  attachInterrupt(digitalPinToInterrupt(PIN_CH1), isrCh0, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_CH2), isrCh1, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_CH3), isrCh2, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_CH4), isrCh3, CHANGE);
  Serial.println("eksi6 chassis ready. Flip ARM switch with throttle centred.");
}

void loop() {
  static uint32_t lastLoop = millis(), lastPrint = 0;
  uint32_t now = millis();
  float dt = (now - lastLoop) / 1000.0f; lastLoop = now;
  if (dt > 0.05f) dt = 0.05f;

  noInterrupts();
  uint32_t w1 = widthUs[0], w2 = widthUs[1], w3 = widthUs[2], w4 = widthUs[3];
  uint32_t l1 = lastMs[0], l2 = lastMs[1], l3 = lastMs[2], l4 = lastMs[3];
  interrupts();

  bool signalOk = (now - l1 < SIGNAL_TIMEOUT_MS) && (now - l2 < SIGNAL_TIMEOUT_MS);
  if (!centresLearned && signalOk) {      // learn centres over the first 0.5 s with signal
    static uint32_t sum1 = 0, sum2 = 0; static int n = 0;
    sum1 += w1; sum2 += w2;
    if (++n >= 50) {
      float c1 = sum1 / (float)n, c2 = sum2 / (float)n;
      if (c1 > 1400 && c1 < 1600) centre1 = c1;
      if (c2 > 1400 && c2 < 1600) centre2 = c2;
      centresLearned = true;
      Serial.printf("Centres learned: CH1 %.0f  CH2 %.0f\n", centre1, centre2);
    }
  }
  float steer = norm(w1, centre1), thr = norm(w2, centre2);
  bool armSw  = (w3 > 1700) && (now - l3 < SIGNAL_TIMEOUT_MS);
  bool rabbit = (w4 < 1300) && (now - l4 < SIGNAL_TIMEOUT_MS);   // DS-600: switch position ~1000 = rabbit, ~2000 = turtle
  readBattery();
  float modeKmh = (rabbit && !battLow) ? KMH_RABBIT : KMH_TURTLE;   // low battery: turtle only

  if (!armSw || !signalOk || battCut) armed = false;
  else if (!armed && centresLearned && thr == 0 && L.kmh == 0 && R.kmh == 0) armed = true;   // arm only standing still, trigger released

  if (!armed) {
    // failsafe / disarmed: firm but smooth stop, never an instant cut
    updateSide(L, 0, ACCEL_KMH_S, FAILSAFE_DECEL_KMH_S, dt);
    updateSide(R, 0, ACCEL_KMH_S, FAILSAFE_DECEL_KMH_S, dt);
  } else {
    float left  = thr + steer * STEER_GAIN;
    float right = thr - steer * STEER_GAIN;
    float m = max(fabsf(left), fabsf(right));
    if (m > 1) { left /= m; right /= m; }
    updateSide(L, left  * modeKmh, ACCEL_KMH_S, DECEL_KMH_S, dt);
    updateSide(R, right * modeKmh, ACCEL_KMH_S, DECEL_KMH_S, dt);
  }

  // Brake line: hold the controllers off whenever we are not driving and standing still,
  // or the battery is cut off. While driving (or slowing down) it is released.
  bool brake = (!armed && L.kmh == 0 && R.kmh == 0) || battCut;
  digitalWrite(PIN_BRAKE, brake ? HIGH : LOW);

  if (now - lastPrint > 200) {
    lastPrint = now;
    Serial.printf("CH1 %4u CH2 %4u CH3 %4u CH4 %4u | sig %d arm %d %s | L %+.2f R %+.2f km/h (%.2f / %.2f V) | bat %.1f V (%.1f / %.1f)%s%s%s%s\n",
                  w1, w2, w3, w4, signalOk, armed, (rabbit && !battLow) ? "RABBIT" : "turtle",
                  L.kmh * L.dirState, R.kmh * R.dirState, L.volts, R.volts, vTotal, vPack1, vPack2,
                  battSense ? "" : " NO-BATT-SENSE", (battSense && !midSense) ? " NO-MID-SENSE" : "",
                  battCut ? " LOW-CUTOFF" : (battLow ? " low" : ""), brake ? " BRAKE" : "");
  }
  delay(10);
}
