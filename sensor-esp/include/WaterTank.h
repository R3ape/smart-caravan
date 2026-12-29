#pragma once

#include <Preferences.h>
#include "Types.h"
#include "WaterFrame.h"

class WaterTank {
 public:
  void begin();
  // Werkseinstellungen: eigenen NVS-Namensraum ("tank-cal") leeren.
  void clearStored() { preferences_.clear(); }
  void tick();
  // Pruefung getrennt von der Uebernahme, damit der Aufrufer erst ALLE
  // zusammengehoerigen Werte pruefen und dann gemeinsam uebernehmen kann.
  static bool calibrationValid(float emptyMm, float fullMm, float capacityLiters);
  bool setCalibration(float emptyMm, float fullMm, float capacityLiters);
  float emptyMm() const { return emptyMm_; }
  float fullMm() const { return fullMm_; }
  float capacityLiters() const { return capacityLiters_; }
  const WaterData& data() const { return data_; }
  SensorStatus status;

 private:
  HardwareSerial serial_{2};
  Preferences preferences_;
  waterframe::Stream stream_;
  waterframe::Health health_;
  uint16_t deadMm_ = 0;   // zuletzt gemessene Rohentfernung in der Totzone (Diagnose)
  uint16_t samples_[5]{};
  uint8_t sampleCount_ = 0, samplePosition_ = 0;
  float emptyMm_ = 630, fullMm_ = 82, capacityLiters_ = 120;
  WaterData data_;
  void store(uint16_t millimeters);
  void invalidate();   // keine verwertbaren Werte (Messfenster und Anzeigewerte leeren)
};
