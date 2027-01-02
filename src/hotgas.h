#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "sensors.h"

// ==========================================================================
// Hot gas valve - STAGE 1 MEASUREMENTS (2027-01-02, DECISIONS.md "stage 1")
//
// Opens the valve (SSR on GPIO32) for a FIXED percentage of a time window.
// No temperature control: the percentage changes only by command.
//
// Commands ("hotgas:<what>"):
//   window=<seconds>   window length. No default - Yossi decides.
//   floor=<deg C>      air temperature that triggers the protection. No default.
//   pct=<0..100>       start / change the percentage. Refused until window
//                      and floor are both set.
//   off                stop: valve closed, protection off.
//
// Protection (works at any percentage while running, also 0%): valve 100%
// open and stays so until a new pct / off command, when
//   - air is at or below the floor,
//   - the air sensor has failed for HOTGAS_SENSOR_FAIL_MS,
//   - the main loop stopped delivering readings for HOTGAS_STALE_MS.
// This is in addition to the independent external controller, not instead.
//
// The pin is driven by a timer, not by loop(), so a slow network cannot
// stretch a valve pulse. Nothing is stored: after a reset the valve is
// closed and the measurement must be started again.
// ==========================================================================

#define HOTGAS_SENSOR_FAIL_MS 5000UL
#define HOTGAS_STALE_MS       15000UL

void hotgasInit();                              // pin LOW, starts the timer
void hotgasUpdate(const SensorSnapshot &s);     // once a second, fresh readings
bool hotgasCommand(const String &value, const char *&note);
bool hotgasRunning();
float hotgasPct();                              // actual (100 in protection), NAN = not running
const char *hotgasProtection();                 // nullptr = not triggered
void hotgasToJson(JsonObject o);
