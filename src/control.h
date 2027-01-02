#pragma once
#include <Arduino.h>
#include "sensors.h"

// ==========================================================================
// Control - PLACEHOLDER (2026-12-05)
//
// The real control (cascade, PID, profile, protections) will be written in
// a separate session, in control.cpp only. main.cpp already calls the three
// functions below in the right places and sends everything in ControlStatus
// to the page, so the control session should not need to touch main.cpp.
//
// Until then: mode is OFF, every value is "no value" (NAN / -1, sent to the
// page as null) and the heater is held LOW all the time. The hot gas valve
// moves only by the stage 1 fixed percentage command (hotgas.h).
// ==========================================================================

#define SSR_HOTGAS_PIN 32
#define SSR_HEATER_PIN 33

enum class ControlMode { OFF, MANUAL, PROFILE, WAIT_YEAST };

#define CONTROL_MAX_ALARMS 8

struct ControlStatus {
  ControlMode mode;

  float liquidTargetC;      // NAN = none
  float airTargetC;         // NAN = none (cascade output)

  float hotGasPct;          // NAN = none
  float heaterPct;          // NAN = none

  // Profile
  const char *profileName;  // nullptr = none
  int stepIndex;            // -1 = none (0-based)
  int stepCount;            // -1 = none
  float stepTargetC;        // NAN = none
  long stepRemainingS;      // -1 = none

  // Active alarms: short codes, e.g. "liquid_sensor_fault"
  const char *alarms[CONTROL_MAX_ALARMS];
  int alarmCount;
};

// Result of a command from the page. In this stage nothing is executed.
struct CommandResult {
  bool accepted;            // command name known and value parsed
  bool executed;            // false for everything in this stage
  const char *note;         // short text shown on the page
};

// Called once from setup(), BEFORE WiFi. Sets both SSR pins LOW.
void controlInit();

// Called once a second with fresh readings (also while nobody is connected).
void controlUpdate(const SensorSnapshot &s);

// Current state, for the once-a-second message to the page.
const ControlStatus &controlStatus();

// A command from the page ("name:value"). name is one of:
// set_target, stop, start_ferm, skip_step, load_profile.
CommandResult controlCommand(const String &name, const String &value);
