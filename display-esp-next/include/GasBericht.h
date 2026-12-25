#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "BleLink.h"
#include "MopekaDecode.h"
#include "Senso4sDecode.h"

// Baut den Gas-Bericht (BleGasReport) aus den Messwerten, die das DISPLAY selbst von den
// Funk-Gassensoren mitgelesen hat. Dieselbe Rechnung wie in sensor-esp/src/App.cpp
// (buildGasReport), nur ohne Simulation und ohne Senso4s-Verbindung: so sehen Anzeige,
// Weboberflaeche und Schnittstelle keinen Unterschied, wer gelesen hat.
//
// BEWUSST ohne Arduino-Abhaengigkeit, damit sie am Rechner geprueft werden kann
// (tests/host/test_gasbericht.cpp).
namespace gasbericht {

struct Kalibrierung {
  float leerMm = 0.0F;     // Mopeka: Hoehe bei leer; 0/0 = nicht kalibriert
  float vollMm = 0.0F;     // Mopeka: Hoehe bei voll
  float fuellKg = 11.0F;   // Fuellgewicht der Flasche (Mopeka) bzw. Gasmenge (Senso4s)
};

inline void leeresBericht(BleGasReport& g, uint8_t quelle) {
  memset(&g, 0, sizeof(g));
  g.version = CARAVAN_BLE_VERSION;
  g.source = quelle;
  g.ageS = 0xFFFF;
  g.heightMm = g.percent = g.kg = NAN;
}

inline void mopeka(const mopeka::State::Snapshot& s, bool zugeordnet, const Kalibrierung& k, BleGasReport& g) {
  leeresBericht(g, GAS_SRC_MOPEKA);
  g.emptyMm = k.leerMm;
  g.fullMm = k.vollMm;
  g.fillKg = k.fuellKg;
  const bool kalibriert = k.vollMm > k.leerMm + 1.0F;
  if (zugeordnet) g.flags |= GAS_FLAG_PAIRED;
  if (kalibriert) g.flags |= GAS_FLAG_CALIBRATED;
  if (s.seen) {
    g.flags |= GAS_FLAG_SEEN;
    g.quality = s.quality;
    g.hardwareId = s.hardwareId;
    g.tempC = s.tempC;
    g.rssi = s.rssi;
    g.sensorMilliV = static_cast<uint16_t>(s.batteryV * 1000.0F);
  }
  if (s.valid) {
    g.flags |= GAS_FLAG_VALID;
    g.heightMm = s.heightMm;
    g.ageS = static_cast<uint16_t>(s.ageMs / 1000UL > 0xFFFEUL ? 0xFFFEUL : s.ageMs / 1000UL);
    if (kalibriert) {
      g.percent = mopeka::percentFromHeight(s.heightMm, k.leerMm, k.vollMm);
      if (isfinite(g.percent)) g.kg = g.percent / 100.0F * g.fillKg;
    }
  }
}

// Der Senso4s rechnet selbst in Prozent; die Gasmenge fuer die Kilogramm gibt der Nutzer am
// Display an, denn Leergewicht und Gasmenge im Sensor lassen sich nur ueber eine Verbindung lesen.
inline void senso4s(const senso4s::State::Snapshot& s, bool zugeordnet, float gasmengeKg, BleGasReport& g) {
  leeresBericht(g, GAS_SRC_SENSO4S);
  g.emptyMm = g.fullMm = NAN;
  g.sensorMilliV = 0xFFFF;
  g.fillKg = gasmengeKg;
  g.flags |= GAS_FLAG_CALIBRATED;
  if (zugeordnet) g.flags |= GAS_FLAG_PAIRED;
  if (s.seen) {
    g.flags |= GAS_FLAG_SEEN;
    g.rssi = s.rssi;
    g.quality = static_cast<uint8_t>(s.reading.status);
    g.sensorMilliV = s.reading.batteryPct;
    g.hardwareId = static_cast<uint8_t>((s.reading.usage & 0x07) | (s.reading.plus ? 0x08 : 0) |
                                        ((s.reading.warn & 0x07) << 4));
    if (s.fresh) g.ageS = static_cast<uint16_t>(s.ageMs / 1000UL > 0xFFFEUL ? 0xFFFEUL : s.ageMs / 1000UL);
  }
  if (s.valid) {
    g.flags |= GAS_FLAG_VALID;
    g.percent = static_cast<float>(s.percent);
    if (isfinite(gasmengeKg) && gasmengeKg > 0.0F) g.kg = g.percent / 100.0F * gasmengeKg;
  }
}

}  // namespace gasbericht
