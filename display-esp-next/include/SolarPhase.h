#pragma once
// Namen und Farbton der Ladephase des Victron-Solarreglers (BleTelemetry.solarState, BLE_SOLAR_*).
#include <cstdint>
#include "BleLink.h"

namespace solarphase {

// Deutscher Schluessel fuer die Anzeige am Display (wird mit tr() uebersetzt).
inline const char* ui(uint8_t s) {
  switch (s) {
    case BLE_SOLAR_OFFLINE: return "Aus";
    case BLE_SOLAR_BULK: return "Bulk";
    case BLE_SOLAR_ABSORPTION: return "Absorption";
    case BLE_SOLAR_FLOAT: return "Float";
    case BLE_SOLAR_STORAGE: return "Lagerung";
    case BLE_SOLAR_EQUALIZE: return "Ausgleich";
    case BLE_SOLAR_FAULT: return "Fehler";
    case BLE_SOLAR_STARTING: return "Start";
    default: return "Aktiv";
  }
}

// Name in der Schnittstelle (/api/telemetry, solar.state); bleibt deutsch und stabil. Die Nummer steht in solar.state_id.
inline const char* json(uint8_t s) {
  switch (s) {
    case BLE_SOLAR_OFFLINE: return "Offline";
    case BLE_SOLAR_BULK: return "Bulk";
    case BLE_SOLAR_ABSORPTION: return "Absorption";
    case BLE_SOLAR_FLOAT: return "Float";
    case BLE_SOLAR_STORAGE: return "Lagerung";
    case BLE_SOLAR_EQUALIZE: return "Ausgleich";
    case BLE_SOLAR_FAULT: return "Fehler";
    case BLE_SOLAR_STARTING: return "Start";
    default: return "Aktiv";
  }
}

enum class Ton : uint8_t { Neutral, Laedt, Fertig, Fehler };

inline Ton ton(uint8_t s) {
  switch (s) {
    case BLE_SOLAR_BULK:
    case BLE_SOLAR_ABSORPTION:
    case BLE_SOLAR_EQUALIZE: return Ton::Laedt;
    case BLE_SOLAR_FLOAT:
    case BLE_SOLAR_STORAGE: return Ton::Fertig;
    case BLE_SOLAR_FAULT: return Ton::Fehler;
    default: return Ton::Neutral;
  }
}

}  // namespace solarphase
