#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

// ==========================================================================
// PT100 two-point calibration (2026-12-31), same method as the brew
// controller (notes/pt100-sensors-and-calibration.md there):
//
//   R_true = scale * R_raw + offset      (R_raw uses the nominal RREF 430)
//
//   ice slurry     0.0 C  -> 100.00 ohm
//   boiling water 99.7 C  -> 138.39 ohm  (Rehovot; another value can be sent)
//
// Commands from the page / WebSocket (port 81):
//   cal:ice        wait until stable, store the raw ice point of both probes
//   cal:boil       same at boiling (cal:boil=99.5 for another boiling point),
//                  then compute, validate and save. Refuses to save if
//                  anything is out of range.
//   cal:verify     probes in ice again: both must read 0 +- 0.05 C
//   cal:cancel     stop waiting
//   cal:clear      erase the coefficients (back to raw readings)
//
// Stable = for BOTH probes: moved less than 0.02 ohm over 10 s (5 s moving
// average, one ADC step is already 0.013 ohm), AND less than 0.02 ohm
// compared with a minute earlier. The second test stops a probe that is
// still creeping slowly from being recorded too early.
//
// Everything is stored in NVS (survives power loss and flashing), including
// the ice point, so a reboot between ice and boiling loses nothing.
// ==========================================================================

#define CAL_LIQUID 0
#define CAL_AIR    1

void calibrationInit();                         // load from NVS
bool calibrationActive();                       // valid coefficients loaded
float calibrationApply(int probe, float rawOhms);

// Once a second with the raw resistances; valid = no MAX31865 fault.
void calibrationTick(float liquidRaw, bool liquidValid, float airRaw, bool airValid);

bool calibrationCommand(const String &value, const char *&note);
void calibrationToJson(JsonObject o);

float pt100OhmsToC(float ohms);                 // IEC 60751
float pt100CToOhms(float c);
