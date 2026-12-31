#include "calibration.h"
#include <Preferences.h>

// --- Stability -------------------------------------------------------------
#define N_SMOOTH      5
#define N_SHORT       10        // seconds
#define N_BUF         70        // 60 s back + a 10 s average
#define N_RECORD      30        // the stored value is a 30 s average
#define STABLE_OHM    0.02f
#define TIMEOUT_MS    (30UL * 60UL * 1000UL)

// --- Plausibility: outside these nothing is saved --------------------------
#define ICE_MIN_OHM   97.0f
#define ICE_MAX_OHM   106.0f
#define BOIL_MIN_OHM  134.0f
#define BOIL_MAX_OHM  148.0f
#define SCALE_MIN     0.95f
#define SCALE_MAX     1.05f
#define OFFSET_MAX    8.0f
#define BOIL_DEFAULT_C 99.7f
#define VERIFY_TOL_C  0.05f

#define CAL_MAGIC 0x59434C31UL   // "YCL1"

struct Stored {
  uint32_t magic;
  float scale[2];
  float offset[2];
};

enum class CalState { IDLE, ICE, BOIL, VERIFY };

static Preferences prefs;
static Stored cal = {};
static bool active = false;
static float iceRaw[2] = {NAN, NAN};
static float boilRaw[2] = {NAN, NAN};
static float verifyC[2] = {NAN, NAN};
static float boilC = BOIL_DEFAULT_C;

static CalState state = CalState::IDLE;
static char message[120] = "";
static float buf[2][N_BUF];   // oldest first
static int count = 0;
static unsigned long startedMs = 0;
static float spread[2] = {NAN, NAN}, drift[2] = {NAN, NAN};

// --- PT100 curve (IEC 60751, Callendar-Van Dusen) ---------------------------
static const double A = 3.9083e-3, B = -5.775e-7, C = -4.183e-12;

float pt100CToOhms(float c) {
  double t = c;
  double r = 1.0 + A * t + B * t * t;
  if (t < 0) r += C * (t - 100.0) * t * t * t;
  return 100.0 * r;
}

float pt100OhmsToC(float ohms) {
  double r = ohms / 100.0;
  double disc = A * A - 4.0 * B * (1.0 - r);
  if (isnan(ohms) || disc < 0) return NAN;
  double t = (-A + sqrt(disc)) / (2.0 * B);
  if (t >= 0) return t;
  for (int i = 0; i < 4; i++) {   // below zero: Newton on the full equation
    double f = 1.0 + A * t + B * t * t + C * (t - 100.0) * t * t * t - r;
    double d = A + 2.0 * B * t + C * (4.0 * t * t * t - 300.0 * t * t);
    t -= f / d;
  }
  return t;
}

// --- Coefficients -----------------------------------------------------------
static bool plausible(float scale, float offset) {
  return scale >= SCALE_MIN && scale <= SCALE_MAX && fabsf(offset) <= OFFSET_MAX;
}

void calibrationInit() {
  prefs.begin("ptcal", false);
  Stored s = {};
  if (prefs.getBytesLength("coef") == sizeof(s)) prefs.getBytes("coef", &s, sizeof(s));
  active = s.magic == CAL_MAGIC && plausible(s.scale[0], s.offset[0]) &&
           plausible(s.scale[1], s.offset[1]);
  if (active) cal = s;
  if (prefs.getBytesLength("ice") == sizeof(iceRaw)) prefs.getBytes("ice", iceRaw, sizeof(iceRaw));
  if (active) {
    Serial.printf("[cal] loaded: liquid scale %.6f offset %.3f | air scale %.6f offset %.3f\n",
                  cal.scale[0], cal.offset[0], cal.scale[1], cal.offset[1]);
  } else {
    Serial.println("[cal] no calibration stored - readings are RAW");
  }
}

bool calibrationActive() { return active; }

float calibrationApply(int p, float raw) {
  return active ? cal.scale[p] * raw + cal.offset[p] : raw;
}

// --- Guided steps -----------------------------------------------------------
static void begin(CalState s, const char *msg) {
  state = s;
  count = 0;
  startedMs = millis();
  spread[0] = spread[1] = drift[0] = drift[1] = NAN;
  strlcpy(message, msg, sizeof(message));
  Serial.printf("[cal] %s\n", message);
}

static void finish(const char *msg) {
  state = CalState::IDLE;
  strlcpy(message, msg, sizeof(message));
  Serial.printf("[cal] %s\n", message);
}

static float mean(const float *v, int n) {
  double sum = 0;
  for (int i = 0; i < n; i++) sum += v[i];
  return sum / n;
}

static bool probeStable(int p) {
  if (count >= N_SHORT + N_SMOOTH - 1) {
    float lo = INFINITY, hi = -INFINITY;
    for (int i = 0; i < N_SHORT; i++) {
      float m = mean(&buf[p][count - N_SMOOTH - i], N_SMOOTH);
      lo = min(lo, m);
      hi = max(hi, m);
    }
    spread[p] = hi - lo;
  }
  if (count < N_BUF) return false;
  drift[p] = mean(&buf[p][N_BUF - N_SHORT], N_SHORT) - mean(&buf[p][0], N_SHORT);
  return spread[p] < STABLE_OHM && fabsf(drift[p]) < STABLE_OHM;
}

static bool inRange(const float *v, float lo, float hi) {
  return v[0] >= lo && v[0] <= hi && v[1] >= lo && v[1] <= hi;   // NAN fails
}

static void recordIce(const float *v) {
  if (!inRange(v, ICE_MIN_OHM, ICE_MAX_OHM)) {
    finish("REFUSED: ice reading not plausible, nothing saved");
    return;
  }
  if (prefs.putBytes("ice", v, sizeof(iceRaw)) != sizeof(iceRaw)) {
    finish("FAILED: could not write to memory");
    return;
  }
  memcpy(iceRaw, v, sizeof(iceRaw));
  finish("ice point recorded");
}

static void recordBoil(const float *v) {
  memcpy(boilRaw, v, sizeof(boilRaw));
  if (!inRange(v, BOIL_MIN_OHM, BOIL_MAX_OHM)) {
    finish("REFUSED: boiling reading not plausible, nothing saved");
    return;
  }
  Stored s = {};
  s.magic = CAL_MAGIC;
  float boilTrue = pt100CToOhms(boilC);
  for (int p = 0; p < 2; p++) {
    s.scale[p] = (boilTrue - 100.0f) / (boilRaw[p] - iceRaw[p]);
    s.offset[p] = 100.0f - s.scale[p] * iceRaw[p];
    Serial.printf("[cal] probe %d: scale %.6f offset %.3f\n", p, s.scale[p], s.offset[p]);
    if (!plausible(s.scale[p], s.offset[p])) {
      finish("REFUSED: coefficients out of range, nothing saved");
      return;
    }
  }
  Stored check = {};
  prefs.putBytes("coef", &s, sizeof(s));
  prefs.getBytes("coef", &check, sizeof(check));
  if (memcmp(&s, &check, sizeof(s)) != 0) {
    finish("FAILED: memory read-back does not match");
    return;
  }
  cal = s;
  active = true;
  finish("calibration saved - now verify in ice");
}

static void recordVerify(const float *v) {
  bool pass = true;
  for (int p = 0; p < 2; p++) {
    verifyC[p] = pt100OhmsToC(calibrationApply(p, v[p]));
    if (!(fabsf(verifyC[p]) <= VERIFY_TOL_C)) pass = false;
  }
  finish(pass ? "VERIFY PASS" : "VERIFY FAIL: outside +-0.05 C");
}

void calibrationTick(float liquidRaw, bool liquidValid, float airRaw, bool airValid) {
  if (state == CalState::IDLE) return;
  unsigned long now = millis();
  if (now - startedMs > TIMEOUT_MS) {
    finish("FAILED: not stable within 30 minutes, nothing saved");
    return;
  }
  if (!liquidValid || !airValid) { count = 0; return; }   // real sensor fault
  // Missed ticks (a WiFi reconnect blocks the loop for some seconds) do not
  // restart the wait: a gap only makes the window longer, i.e. stricter.

  if (count == N_BUF) {
    for (int p = 0; p < 2; p++) memmove(&buf[p][0], &buf[p][1], (N_BUF - 1) * sizeof(float));
    count--;
  }
  buf[0][count] = liquidRaw;
  buf[1][count] = airRaw;
  count++;

  bool a = probeStable(0), b = probeStable(1);   // both, so both are reported
  if (!a || !b) return;

  float v[2];
  for (int p = 0; p < 2; p++) v[p] = mean(&buf[p][N_BUF - N_RECORD], N_RECORD);
  Serial.printf("[cal] stable: liquid %.3f ohm, air %.3f ohm (raw)\n", v[0], v[1]);
  if (state == CalState::ICE) recordIce(v);
  else if (state == CalState::BOIL) recordBoil(v);
  else recordVerify(v);
}

bool calibrationCommand(const String &value, const char *&note) {
  if (value == "ice") {
    begin(CalState::ICE, "ice: waiting for both probes to settle");
  } else if (value == "boil" || value.startsWith("boil=")) {
    if (isnan(iceRaw[0]) || isnan(iceRaw[1])) { note = "do the ice point first"; return false; }
    float t = value == "boil" ? BOIL_DEFAULT_C : value.substring(5).toFloat();
    if (t < 90.0f || t > 102.0f) { note = "boiling point must be 90-102 C"; return false; }
    boilC = t;
    begin(CalState::BOIL, "boiling: waiting for both probes to settle");
  } else if (value == "verify") {
    if (!active) { note = "no calibration to verify"; return false; }
    verifyC[0] = verifyC[1] = NAN;
    begin(CalState::VERIFY, "verify: waiting for both probes to settle");
  } else if (value == "cancel") {
    finish("cancelled");
  } else if (value == "clear") {
    prefs.remove("coef");
    active = false;
    finish("calibration erased - readings are RAW");
  } else {
    note = "use ice, boil, verify, cancel or clear";
    return false;
  }
  note = message;
  return true;
}

// --- Status -----------------------------------------------------------------
static void num(JsonObject o, const char *key, float x, int digits) {
  if (isnan(x)) o[key] = nullptr;
  else o[key] = serialized(String(x, (unsigned int)digits));
}

void calibrationToJson(JsonObject o) {
  static const char *names[] = {"idle", "ice", "boil", "verify"};
  o["active"] = active;
  o["state"] = names[(int)state];
  o["msg"] = message;
  o["samples"] = state == CalState::IDLE ? 0 : count;
  o["samples_needed"] = N_BUF;
  num(o, "boil_c", boilC, 2);
  for (int p = 0; p < 2; p++) {
    JsonObject q = o[p == 0 ? "liquid" : "air"].to<JsonObject>();
    num(q, "scale", active ? cal.scale[p] : NAN, 6);
    num(q, "offset", active ? cal.offset[p] : NAN, 4);
    num(q, "ice_raw", iceRaw[p], 3);
    num(q, "boil_raw", boilRaw[p], 3);
    num(q, "spread_10s", spread[p], 4);
    num(q, "drift_60s", drift[p], 4);
    num(q, "verify_c", verifyC[p], 3);
  }
}
