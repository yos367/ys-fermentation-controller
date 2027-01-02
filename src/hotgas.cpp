#include "hotgas.h"
#include "control.h"
#include <esp_timer.h>

// See hotgas.h. Only the timer callback writes the pin.

static volatile bool running = false;
static volatile float pct = 0;
static volatile uint32_t windowMs = 0;          // 0 = not set
static volatile uint32_t windowStartMs = 0;
static volatile uint32_t lastUpdateMs = 0;
static const char *volatile protection = nullptr;

static float floorC = NAN;                      // NAN = not set
static uint32_t airBadSinceMs = 0;              // 0 = air sensor fine
static esp_timer_handle_t timer;

static void onTimer(void *) {
  if (!running) { digitalWrite(SSR_HOTGAS_PIN, LOW); return; }
  // loop() runs on the other core: take its time stamps BEFORE "now", so a
  // stamp written in between can never look like it is in the future.
  uint32_t updated = lastUpdateMs, started = windowStartMs;
  uint32_t now = millis();
  if (!protection && now - updated > HOTGAS_STALE_MS) protection = "loop_stalled";
  if (protection) { digitalWrite(SSR_HOTGAS_PIN, HIGH); return; }
  uint32_t phase = (now - started) % windowMs;
  digitalWrite(SSR_HOTGAS_PIN, phase < pct / 100.0f * windowMs ? HIGH : LOW);
}

void hotgasInit() {
  pinMode(SSR_HOTGAS_PIN, OUTPUT);
  digitalWrite(SSR_HOTGAS_PIN, LOW);
  esp_timer_create_args_t args = {};
  args.callback = onTimer;
  args.name = "hotgas";
  ESP_ERROR_CHECK(esp_timer_create(&args, &timer));
  ESP_ERROR_CHECK(esp_timer_start_periodic(timer, 50000));  // 50 ms
}

static void checkProtection(const SensorSnapshot &s) {
  uint32_t now = millis();
  if (s.air.ok) airBadSinceMs = 0;
  else if (airBadSinceMs == 0) airBadSinceMs = now | 1;     // never 0

  if (!running || protection) return;
  if (s.air.ok && s.air.tempC <= floorC) protection = "air_below_floor";
  else if (airBadSinceMs && now - airBadSinceMs >= HOTGAS_SENSOR_FAIL_MS) protection = "air_sensor_fault";
  if (protection) Serial.printf("[hotgas] PROTECTION %s - valve 100%%\n", (const char *)protection);
}

void hotgasUpdate(const SensorSnapshot &s) {
  lastUpdateMs = millis();
  checkProtection(s);
}

static bool number(const String &text, float &x) {
  char *end = nullptr;
  x = strtof(text.c_str(), &end);
  return text.length() > 0 && end && *end == '\0' && isfinite(x);
}

bool hotgasCommand(const String &value, const char *&note) {
  if (value == "off") {
    running = false;
    protection = nullptr;
    note = "off - valve closed";
    Serial.println("[hotgas] OFF");
    return true;
  }
  int eq = value.indexOf('=');
  String key = eq < 0 ? value : value.substring(0, eq);
  float x;
  if (eq < 0 || !number(value.substring(eq + 1), x)) { note = "use window=, floor=, pct= or off"; return false; }

  if (key == "window") {
    if (x < 2 || x > 600) { note = "window must be 2 to 600 s"; return false; }
    windowStartMs = millis();
    windowMs = (uint32_t)(x * 1000);
    note = "window set";
  } else if (key == "floor") {
    if (x < -30 || x > 40) { note = "floor must be -30 to 40 C"; return false; }
    floorC = x;
    note = "floor set";
  } else if (key == "pct") {
    if (x < 0 || x > 100) { note = "pct must be 0 to 100"; return false; }
    if (windowMs == 0 || isnan(floorC)) { note = "set window and floor first"; return false; }
    pct = x;
    windowStartMs = millis();
    protection = nullptr;      // re-checked within a second by hotgasUpdate()
    running = true;
    note = "running";
  } else {
    note = "use window=, floor=, pct= or off";
    return false;
  }
  Serial.printf("[hotgas] %s\n", value.c_str());
  return true;
}

bool hotgasRunning() { return running; }
float hotgasPct() { return !running ? NAN : (protection ? 100.0f : pct); }
const char *hotgasProtection() { return protection; }

void hotgasToJson(JsonObject o) {
  o["running"] = (bool)running;
  if (running) o["set_pct"] = (float)pct; else o["set_pct"] = nullptr;
  if (windowMs) o["window_s"] = windowMs / 1000.0f; else o["window_s"] = nullptr;
  if (isnan(floorC)) o["floor_c"] = nullptr; else o["floor_c"] = floorC;
  const char *p = protection;
  if (p) o["protection"] = p; else o["protection"] = nullptr;
}
