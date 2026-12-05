#include <Arduino.h>
#include <Adafruit_MAX31865.h>

// ==========================================================================
// Stage 1 sensor test - fermentation controller (2026-12-05)
//
// Reads the three sensors once a second and prints one line per sensor.
// Raw readings only: no calibration offsets, no Beta for the NTC.
//
//   Liquid PT100 (MAX31865 #1): CLK 18, SDO 19, SDI 14, CS 5
//   Air    PT100 (MAX31865 #2): CLK 16, SDO 17, SDI  4, CS 22
//   Both boards: 2-wire (lesson from the 780C fault), RREF 430, RNOMINAL 100.
//   No line is shared between the two boards.
//
//   Room NTC: 3.3V -> 10K fixed -> GPIO34 -> NTC -> GND
//     V34 = 3.3 * Rntc / (10K + Rntc)  =>  Rntc = 10K * V34 / (3.3 - V34)
//
//   Relays: GPIO32 (hot gas SSR) and GPIO33 (heater SSR) are outputs held
//   LOW for the whole test. Nothing here ever turns them on.
// ==========================================================================

// --- Relays: set LOW first thing in setup() --------------------------------
#define SSR_HOTGAS_PIN 32
#define SSR_HEATER_PIN 33

// --- Liquid sensor (board #1) ----------------------------------------------
#define LIQ_CLK 18
#define LIQ_SDO 19   // MISO
#define LIQ_SDI 14   // MOSI
#define LIQ_CS  5

// --- Air sensor (board #2) -------------------------------------------------
#define AIR_CLK 16
#define AIR_SDO 17   // MISO
#define AIR_SDI 4    // MOSI
#define AIR_CS  22

#define RREF     430.0
#define RNOMINAL 100.0
#define WIRES    MAX31865_2WIRE

// --- Room NTC --------------------------------------------------------------
#define NTC_PIN        34
#define NTC_R_FIXED    10000.0   // ohm, the fixed resistor to 3.3V
#define NTC_VSUPPLY_MV 3300.0    // nominal 3V3 rail (not measured)
#define NTC_SAMPLES    32

#define READ_PERIOD_MS 1000UL

// Library argument order: (CS, MOSI=SDI, MISO=SDO, CLK)
Adafruit_MAX31865 liquid = Adafruit_MAX31865(LIQ_CS, LIQ_SDI, LIQ_SDO, LIQ_CLK);
Adafruit_MAX31865 air    = Adafruit_MAX31865(AIR_CS, AIR_SDI, AIR_SDO, AIR_CLK);

unsigned long lastReadMs = 0;
unsigned long sampleNo = 0;

void printFaultBits(uint8_t fault) {
  if (fault & MAX31865_FAULT_HIGHTHRESH) Serial.print(" HighThresh");
  if (fault & MAX31865_FAULT_LOWTHRESH)  Serial.print(" LowThresh");
  if (fault & MAX31865_FAULT_REFINLOW)   Serial.print(" REFIN-low");
  if (fault & MAX31865_FAULT_REFINHIGH)  Serial.print(" REFIN-high");
  if (fault & MAX31865_FAULT_RTDINLOW)   Serial.print(" RTDIN-low");
  if (fault & MAX31865_FAULT_OVUV)       Serial.print(" Under/OverVolt");
}

// One conversion per sensor: temperature and resistance come from the SAME
// raw value, so they always agree with each other.
void reportPt100(const char *name, Adafruit_MAX31865 &sensor) {
  uint16_t raw = sensor.readRTD();
  uint8_t fault = sensor.readFault();
  float ohms = (raw / 32768.0) * RREF;
  float tempC = sensor.calculateTemperature(raw, RNOMINAL, RREF);

  Serial.printf("%-7s T=%7.2f C  R=%7.2f ohm  raw=%5u  fault=",
                name, tempC, ohms, raw);
  if (fault == 0) {
    Serial.print("none");
  } else {
    Serial.printf("0x%02X", fault);
    printFaultBits(fault);
    sensor.clearFault();
  }
  Serial.println();
}

void reportNtc() {
  // Average several samples. analogReadMilliVolts() applies the chip's
  // factory ADC calibration (eFuse).
  uint32_t rawSum = 0;
  uint32_t mvSum = 0;
  for (int i = 0; i < NTC_SAMPLES; i++) {
    rawSum += analogRead(NTC_PIN);
    mvSum += analogReadMilliVolts(NTC_PIN);
  }
  float rawAvg = rawSum / (float)NTC_SAMPLES;
  float mv = mvSum / (float)NTC_SAMPLES;

  Serial.printf("ROOM    ADC=%7.1f  V=%6.1f mV  ", rawAvg, mv);
  if (rawAvg > 4080) {
    Serial.println("R=---  NTC OPEN? (pin at 3.3V)");
  } else if (rawAvg < 15) {
    Serial.println("R=---  NTC SHORT? (pin at 0V)");
  } else {
    float rNtc = NTC_R_FIXED * mv / (NTC_VSUPPLY_MV - mv);
    Serial.printf("R_ntc=%8.0f ohm\n", rNtc);
  }
}

void setup() {
  // Relays off before anything else.
  pinMode(SSR_HOTGAS_PIN, OUTPUT);
  digitalWrite(SSR_HOTGAS_PIN, LOW);
  pinMode(SSR_HEATER_PIN, OUTPUT);
  digitalWrite(SSR_HEATER_PIN, LOW);

  Serial.begin(115200);
  delay(1000);

  pinMode(LIQ_CS, OUTPUT);
  pinMode(AIR_CS, OUTPUT);
  digitalWrite(LIQ_CS, HIGH);
  digitalWrite(AIR_CS, HIGH);

  liquid.begin(WIRES);
  air.begin(WIRES);

  analogReadResolution(12);
  analogSetPinAttenuation(NTC_PIN, ADC_11db);

  Serial.println();
  Serial.println("=== Fermentation controller - stage 1 sensor test ===");
  Serial.println("PT100 x2 (2-wire, RREF 430, RNOMINAL 100) + room NTC on GPIO34");
  Serial.println("SSR GPIO32 / GPIO33 held LOW");
}

void loop() {
  if (millis() - lastReadMs < READ_PERIOD_MS) return;
  lastReadMs = millis();
  sampleNo++;

  Serial.printf("--- #%lu  t=%lus ---\n", sampleNo, millis() / 1000);
  reportPt100("LIQUID", liquid);
  reportPt100("AIR", air);
  reportNtc();
}
