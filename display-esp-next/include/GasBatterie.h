#pragma once
// Batterie des Funk-Gassensors in Prozent (Anzeige und Warnliste nutzen dieselbe Rechnung).
#include "BleLink.h"
#include "Telemetry.h"

// Sensorbatterie in Prozent, wie ESPHome: CR2032, 2,2 V leer, 2,85 V voll.
inline int mopekaBatteriePct(uint16_t milliV) {
  const float p = (milliV / 1000.0F - 2.2F) / 0.65F * 100.0F;
  return p < 0 ? 0 : p > 100 ? 100 : static_cast<int>(p);
}

// Mopeka liefert mV (umgerechnet), der Senso4s gleich Prozent (0xFFFF = unbekannt).
// -1 = keine Angabe.
inline int gasBatteriePct(const Telemetry& t, uint8_t quelle) {
  if (!t.gasReportKnown || !(t.gasFlags & GAS_FLAG_SEEN)) return -1;
  if (quelle == GAS_SRC_MOPEKA) return t.gasSensorMilliV > 0 ? mopekaBatteriePct(t.gasSensorMilliV) : -1;
  if (quelle == GAS_SRC_SENSO4S) return t.gasSensorMilliV <= 100 ? static_cast<int>(t.gasSensorMilliV) : -1;
  return -1;
}
