#include "compressor.h"

// See compressor.h. Manual test only - no automatic logic here on purpose.

static unsigned long offSinceMs = 0;   // when it was last switched off (or booted)

void compressorInit() {
  pinMode(COMPRESSOR_PIN, OUTPUT);
  digitalWrite(COMPRESSOR_PIN, LOW);
  offSinceMs = millis();   // reboot = switch-off: the lock runs from boot
}

bool compressorIsOn() {
  return digitalRead(COMPRESSOR_PIN) == HIGH;
}

long compressorLockRemainingS() {
  if (compressorIsOn()) return 0;
  unsigned long offFor = millis() - offSinceMs;
  if (offFor >= COMPRESSOR_MIN_OFF_MS) return 0;
  return (long)((COMPRESSOR_MIN_OFF_MS - offFor + 999UL) / 1000UL);  // round up
}

CompressorResult compressorSet(bool on) {
  CompressorResult r;
  r.waitS = -1;

  if (!on) {
    if (compressorIsOn()) {
      digitalWrite(COMPRESSOR_PIN, LOW);
      offSinceMs = millis();
      Serial.println("[compressor] OFF (from page) - 3 min lock started");
      r.note = "off - 3 min lock started";
    } else {
      r.note = "already off";
    }
    r.executed = true;
    return r;
  }

  if (compressorIsOn()) {
    r.executed = true;
    r.note = "already on";
    return r;
  }

  long wait = compressorLockRemainingS();
  if (wait > 0) {
    Serial.printf("[compressor] ON refused - minimum off time, %ld s left\n", wait);
    r.executed = false;
    r.note = "minimum off time - not yet";
    r.waitS = wait;
    return r;
  }

  digitalWrite(COMPRESSOR_PIN, HIGH);
  Serial.println("[compressor] ON (from page)");
  r.executed = true;
  r.note = "on";
  return r;
}
