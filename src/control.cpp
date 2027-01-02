#include "control.h"
#include "hotgas.h"

// ==========================================================================
// PLACEHOLDER - see control.h. No control logic here on purpose.
// ==========================================================================

static ControlStatus st;

static void heaterLow() {
  digitalWrite(SSR_HEATER_PIN, LOW);
}

void controlInit() {
  hotgasInit();
  pinMode(SSR_HEATER_PIN, OUTPUT);
  heaterLow();

  st.mode = ControlMode::OFF;
  st.liquidTargetC = NAN;
  st.airTargetC = NAN;
  st.hotGasPct = NAN;
  st.heaterPct = NAN;
  st.profileName = nullptr;
  st.stepIndex = -1;
  st.stepCount = -1;
  st.stepTargetC = NAN;
  st.stepRemainingS = -1;
  st.alarmCount = 0;
}

void controlUpdate(const SensorSnapshot &s) {
  // No control yet. Heater stays LOW. The hot gas valve follows only the
  // fixed percentage of the stage 1 measurement (hotgas.cpp).
  heaterLow();
  hotgasUpdate(s);
  st.mode = hotgasRunning() ? ControlMode::MANUAL : ControlMode::OFF;
  st.hotGasPct = hotgasPct();

  // Sensor faults are already real alarms, even without control.
  st.alarmCount = 0;
  if (!s.liquid.ok) st.alarms[st.alarmCount++] = "liquid_sensor_fault";
  if (!s.air.ok) st.alarms[st.alarmCount++] = "air_sensor_fault";
  if (!s.room.ohmsValid) st.alarms[st.alarmCount++] = "room_sensor_fault";
  if (hotgasProtection()) st.alarms[st.alarmCount++] = "hotgas_protection";
}

const ControlStatus &controlStatus() { return st; }

CommandResult controlCommand(const String &name, const String &value) {
  CommandResult r;
  r.executed = false;

  if (name == "set_target") {
    // Only check that it is a number; limits belong to the control session.
    char *end = nullptr;
    strtod(value.c_str(), &end);
    r.accepted = value.length() > 0 && end && *end == '\0';
    r.note = r.accepted ? "received - control not built yet" : "not a number";
  } else if (name == "stop" || name == "start_ferm" || name == "skip_step" ||
             name == "load_profile") {
    r.accepted = true;
    r.note = "received - control not built yet";
  } else {
    r.accepted = false;
    r.note = "unknown command";
  }
  return r;
}
