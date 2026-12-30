#pragma once
// Uebersetzt den Ladezustand des Victron-Solarreglers (Text aus dem Funk-Datensatz oder aus VE.Direct)
// in den Code, den der Sensor ans Display schickt (BLE_SOLAR_* in BleLink.h).
#include <cstdint>
#include <cstring>
#include "BleLink.h"

inline uint8_t mapSolarState(const char* s) {
  if (!s) return BLE_SOLAR_OFFLINE;
  if (strstr(s, "BULK") || strstr(s, "Bulk")) return BLE_SOLAR_BULK;
  if (strstr(s, "ABS") || strstr(s, "Abs")) return BLE_SOLAR_ABSORPTION;
  if (strstr(s, "FLOAT") || strstr(s, "Float")) return BLE_SOLAR_FLOAT;
  if (strstr(s, "STORAGE") || strstr(s, "Storage")) return BLE_SOLAR_STORAGE;
  if (strstr(s, "EQUALIZE") || strstr(s, "Equalize")) return BLE_SOLAR_EQUALIZE;
  if (strstr(s, "FAULT") || strstr(s, "Fault")) return BLE_SOLAR_FAULT;
  if (strstr(s, "STARTING") || strstr(s, "Starting")) return BLE_SOLAR_STARTING;
  if (strstr(s, "OFF") || strstr(s, "Off")) return BLE_SOLAR_OFFLINE;
  return BLE_SOLAR_OTHER;
}
