// Prueft die Abbildung des Ladezustands des Victron-Reglers (Text aus Funk-Datensatz und VE.Direct) auf den Code,
// den der Sensor ans Display schickt.
#include <cstdio>
#include <cstring>
#include "SolarState.h"

static int fehler = 0;
static void pruefe(bool ok, const char* was) { if (!ok) { ++fehler; printf("  FEHLER: %s\n", was); } }

int main() {
  struct { const char* text; uint8_t code; } faelle[] = {
    {"OFF", BLE_SOLAR_OFFLINE},       {"FAULT", BLE_SOLAR_FAULT},       {"BULK", BLE_SOLAR_BULK},
    {"ABSORPTION", BLE_SOLAR_ABSORPTION}, {"FLOAT", BLE_SOLAR_FLOAT},   {"STORAGE", BLE_SOLAR_STORAGE},
    {"EQUALIZE", BLE_SOLAR_EQUALIZE}, {"STARTING", BLE_SOLAR_STARTING}, {"UNKNOWN", BLE_SOLAR_OTHER},
  };
  for (const auto& f : faelle) {
    char was[64]; snprintf(was, sizeof(was), "Text %s", f.text);
    pruefe(mapSolarState(f.text) == f.code, was);
  }
  pruefe(mapSolarState(nullptr) == BLE_SOLAR_OFFLINE, "kein Text = offline");
  pruefe(BLE_SOLAR_OFFLINE == 0 && BLE_SOLAR_BULK == 1 && BLE_SOLAR_ABSORPTION == 2 && BLE_SOLAR_FLOAT == 3 && BLE_SOLAR_OTHER == 4,
         "alte Nummern unveraendert");
  pruefe(BLE_SOLAR_STORAGE == 5 && BLE_SOLAR_EQUALIZE == 6 && BLE_SOLAR_FAULT == 7 && BLE_SOLAR_STARTING == 8, "neue Nummern");
  if (fehler) { printf("%d Fehler\n", fehler); return 1; }
  printf("OK\n");
  return 0;
}
