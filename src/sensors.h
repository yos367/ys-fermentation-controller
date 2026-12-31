#pragma once
#include <Arduino.h>

// ==========================================================================
// Sensors - fermentation controller
//
// Same hardware settings that were proven on this board in
// src/tests/sensor_test.cpp (2026-12-05):
//   Liquid PT100 (MAX31865 #1): CLK 18, SDO 19, SDI 14, CS 5
//   Air    PT100 (MAX31865 #2): CLK 16, SDO 17, SDI  4, CS 22
//   Both boards 2-wire, RREF 430, RNOMINAL 100, no shared line.
//   Room NTC: 3.3V -> 10K fixed -> GPIO34 -> NTC -> GND, 32-sample average,
//   chip ADC calibration via analogReadMilliVolts().
//
// Two-point PT100 calibration is applied here (calibration.cpp). Every
// reading carries both the calibrated and the raw value. Without a stored
// calibration the two are equal.
// The room NTC has no temperature yet: its Beta is unknown and will come
// from the two-point calibration against the air PT100 (DECISIONS.md).
// Until then only its resistance is reported and the temperature is "no
// value".
// ==========================================================================

struct Pt100Reading {
  bool ok;            // true = temperature is usable
  float tempC;        // calibrated; valid only when ok
  float ohms;         // calibrated
  float rawTempC;     // as measured, no calibration
  float rawOhms;
  uint8_t faultBits;  // raw MAX31865 fault register (0 = none)
  const char *fault;  // nullptr when ok, otherwise a short code
};

struct NtcReading {
  bool ok;            // true = temperature is usable (needs Beta - not yet)
  float tempC;
  bool ohmsValid;     // false when the pin looks open / shorted
  float ohms;
  float millivolts;
  const char *fault;  // nullptr when ok
};

struct SensorSnapshot {
  Pt100Reading liquid;
  Pt100Reading air;
  NtcReading room;
};

void sensorsInit();
void sensorsRead(SensorSnapshot &out);  // one full read of all three (~100 ms)
