#pragma once
#include <Arduino.h>

// ==========================================================================
// Compressor relay - MANUAL TEST ONLY (2026-12-18)
//
// Hardware (Yossi): 5V relay module JQC-3FF-S-Z, high level trigger.
//   VCC -> VIN, GND -> GND, IN -> GPIO26. No pull-down resistor on IN.
//   NO contact in series with the Danfoss controller -> condensing unit
//   contactor coil. The Danfoss is an independent protection with its own
//   cut-out point, unrelated to this code.
//
// What this does: one button on the page turns GPIO26 on / off. Nothing
// else. NO automatic logic - not by temperature, not by hot gas. The real
// operating logic is open and will be planned separately (DECISIONS.md).
//
// Rules:
//   - Default OFF. GPIO26 goes LOW as the very first thing in setup().
//   - Minimum off time COMPRESSOR_MIN_OFF_MS (3 min, Yossi 2026-12-18)
//     before it may be turned on again. A reboot counts as a switch-off
//     (the pin drops LOW during reset), so the lock also runs after boot.
//   - If the page disconnects, the relay stays as it is.
// ==========================================================================

#define COMPRESSOR_PIN         26
#define COMPRESSOR_MIN_OFF_MS  (3UL * 60UL * 1000UL)

struct CompressorResult {
  bool executed;        // pin state changed (or already in the asked state)
  const char *note;     // short text for the page
  long waitS;           // seconds left on the lock, -1 if not locked
};

// First line of setup(): pin OUTPUT + LOW, starts the minimum-off timer.
void compressorInit();

// From the page: on = true / false.
CompressorResult compressorSet(bool on);

bool compressorIsOn();          // actual pin level
long compressorLockRemainingS(); // seconds until ON is allowed, 0 if allowed now
