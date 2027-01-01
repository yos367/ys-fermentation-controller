#include "sensors.h"
#include "calibration.h"
#include <Adafruit_MAX31865.h>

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
#define WIRES    MAX31865_2WIRE

// --- Room NTC --------------------------------------------------------------
#define NTC_PIN        34
#define NTC_R_FIXED    10000.0   // ohm, the fixed resistor to 3.3V
#define NTC_VSUPPLY_MV 3300.0    // nominal 3V3 rail (not measured)
#define NTC_SAMPLES    32
// Two-point calibration against the air PT100, 2027-01-01 (DECISIONS.md).
// New NTC, fixed resistor or cable = measure both points again.
#define NTC_CAL_WARM_OHM 12541.0
#define NTC_CAL_WARM_C   19.305
#define NTC_BETA         3395.6     // computed from the two points, not a datasheet value

// Plausibility window for a PT100 reading. Outside it the value is treated
// as a sensor fault, not as a temperature. Wide on purpose: it only catches
// a broken / shorted sensor, it is not a process limit.
#define PT100_MIN_C -40.0f
#define PT100_MAX_C 100.0f
// Same wide window for the room NTC.
#define NTC_MIN_C PT100_MIN_C
#define NTC_MAX_C PT100_MAX_C

// Library argument order: (CS, MOSI=SDI, MISO=SDO, CLK)
static Adafruit_MAX31865 liquid(LIQ_CS, LIQ_SDI, LIQ_SDO, LIQ_CLK);
static Adafruit_MAX31865 air(AIR_CS, AIR_SDI, AIR_SDO, AIR_CLK);

void sensorsInit() {
  pinMode(LIQ_CS, OUTPUT);
  pinMode(AIR_CS, OUTPUT);
  digitalWrite(LIQ_CS, HIGH);
  digitalWrite(AIR_CS, HIGH);

  liquid.begin(WIRES);
  air.begin(WIRES);

  analogReadResolution(12);
  analogSetPinAttenuation(NTC_PIN, ADC_11db);
}

// One conversion per sensor: temperature and resistance come from the SAME
// raw value, exactly as in sensor_test.cpp.
static void readPt100(Adafruit_MAX31865 &sensor, int probe, Pt100Reading &r) {
  uint16_t raw = sensor.readRTD();
  uint8_t fault = sensor.readFault();
  r.rawOhms = (raw / 32768.0) * RREF;
  r.rawTempC = pt100OhmsToC(r.rawOhms);
  r.ohms = calibrationApply(probe, r.rawOhms);
  r.tempC = pt100OhmsToC(r.ohms);
  r.faultBits = fault;

  if (fault != 0) {
    sensor.clearFault();
    r.ok = false;
    r.fault = "fault";
  } else if (isnan(r.tempC) || r.tempC < PT100_MIN_C || r.tempC > PT100_MAX_C) {
    r.ok = false;
    r.fault = "out_of_range";
  } else {
    r.ok = true;
    r.fault = nullptr;
  }
}

static void readNtc(NtcReading &r) {
  uint32_t rawSum = 0;
  uint32_t mvSum = 0;
  for (int i = 0; i < NTC_SAMPLES; i++) {
    rawSum += analogRead(NTC_PIN);
    mvSum += analogReadMilliVolts(NTC_PIN);
  }
  float rawAvg = rawSum / (float)NTC_SAMPLES;
  r.millivolts = mvSum / (float)NTC_SAMPLES;
  r.ok = false;
  r.tempC = NAN;

  if (rawAvg > 4080) {
    r.ohmsValid = false;
    r.ohms = NAN;
    r.fault = "open";
  } else if (rawAvg < 15) {
    r.ohmsValid = false;
    r.ohms = NAN;
    r.fault = "short";
  } else {
    r.ohmsValid = true;
    r.ohms = NTC_R_FIXED * r.millivolts / (NTC_VSUPPLY_MV - r.millivolts);
    float t = 1.0 / (1.0 / (NTC_CAL_WARM_C + 273.15) +
                     log(r.ohms / NTC_CAL_WARM_OHM) / NTC_BETA) - 273.15;
    if (isnan(t) || t < NTC_MIN_C || t > NTC_MAX_C) {
      r.fault = "out_of_range";
    } else {
      r.tempC = t;
      r.ok = true;
      r.fault = nullptr;
    }
  }
}

void sensorsRead(SensorSnapshot &out) {
  readPt100(liquid, CAL_LIQUID, out.liquid);
  readPt100(air, CAL_AIR, out.air);
  readNtc(out.room);
}
