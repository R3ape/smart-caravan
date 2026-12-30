#pragma once

#include <Arduino.h>

struct SensorStatus {
  bool online = false;
  const char* error = "not initialized";
  uint32_t updatedAt = 0;
  uint8_t diag = 0;   // Ursachencode fuer das Display (BMS_DIAG_* / SOLAR_DIAG_*), 0 = keiner

  uint32_t ageMs() const { return updatedAt == 0 ? UINT32_MAX : millis() - updatedAt; }
  void success() { online = true; error = ""; updatedAt = millis(); diag = 0; }
  void fail(const char* message, uint8_t code = 0) { online = false; error = message; diag = code; }
};

struct BatteryData {
  float soc = NAN, voltage = NAN, current = NAN, power = NAN, temperature = NAN;
  float cellMin = NAN, cellMax = NAN, cellDiff = NAN;
  float remainAh = NAN, fullAh = NAN;  // Rest-/Nennkapazitaet (fuer Restlaufzeit)
  uint16_t cycles = 0;
  bool charging = false, discharging = false;
  uint8_t cellCount = 0;
};

struct SolarData {
  float power = NAN, current = NAN, pvVoltage = NAN, batteryVoltage = NAN;
  const char* state = "OFFLINE";
};

struct WaterData {
  float percent = NAN, liters = NAN;
  uint16_t distanceMm = 0;
};

struct ClimateData {
  float inside = NAN, humidity = NAN, pressure = NAN, outside = NAN, awning = NAN;
};

struct LevelData {
  float rollDegrees = NAN, pitchDegrees = NAN;
  float rollMm = NAN, pitchMm = NAN;
  float rawRollDegrees = NAN, rawPitchDegrees = NAN;
};
