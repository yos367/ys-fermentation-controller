#include <Arduino.h>

// ==========================================================================
// SSR identification test - fermentation controller (2026-12-05)
//
// NO 230V connected. Only checks that each GPIO drives its SSR (input LED),
// and which physical SSR is on which pin.
//
//   GPIO32 -> hot gas valve SSR (per DECISIONS.md)
//   GPIO33 -> heater SSR (per DECISIONS.md)
//
// Both outputs start LOW. Only ONE pin can blink at a time.
// Commands over Serial (115200), each followed by Enter:
//   32  -> blink GPIO32 (1 s on / 1 s off), GPIO33 forced LOW
//   33  -> blink GPIO33 (1 s on / 1 s off), GPIO32 forced LOW
//   0   -> both LOW, no blinking
// ==========================================================================

#define SSR_HOTGAS_PIN 32
#define SSR_HEATER_PIN 33
#define BLINK_MS 1000UL

int activePin = -1;          // -1 = nothing blinking
bool pinHigh = false;
unsigned long lastToggleMs = 0;
String cmd;

void allOff() {
  digitalWrite(SSR_HOTGAS_PIN, LOW);
  digitalWrite(SSR_HEATER_PIN, LOW);
  activePin = -1;
  pinHigh = false;
}

void handleCommand(const String &c) {
  allOff();
  if (c == "32") {
    activePin = SSR_HOTGAS_PIN;
  } else if (c == "33") {
    activePin = SSR_HEATER_PIN;
  } else if (c != "0") {
    Serial.printf("Unknown command '%s' - use 32, 33 or 0. All OFF.\n", c.c_str());
    return;
  }
  lastToggleMs = millis() - BLINK_MS;  // start the first ON right away
  if (activePin < 0) Serial.println("MODE: all OFF");
  else Serial.printf("MODE: blinking GPIO%d (other pin LOW)\n", activePin);
}

void setup() {
  // Outputs LOW before anything else.
  pinMode(SSR_HOTGAS_PIN, OUTPUT);
  pinMode(SSR_HEATER_PIN, OUTPUT);
  allOff();

  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.println("=== SSR identification test (no 230V) ===");
  Serial.println("Commands: 32 = blink GPIO32, 33 = blink GPIO33, 0 = all off");
  Serial.println("MODE: all OFF");
}

void loop() {
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\n' || ch == '\r') {
      cmd.trim();
      if (cmd.length()) handleCommand(cmd);
      cmd = "";
    } else {
      cmd += ch;
    }
  }

  if (activePin < 0) return;
  if (millis() - lastToggleMs < BLINK_MS) return;
  lastToggleMs = millis();
  pinHigh = !pinHigh;
  digitalWrite(activePin, pinHigh ? HIGH : LOW);
  Serial.printf("GPIO%d = %s\n", activePin, pinHigh ? "HIGH (SSR should be ON)" : "LOW");
}
