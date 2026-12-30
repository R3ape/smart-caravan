// Prueft die Namen und den Farbton der Ladephase am Display und in der Schnittstelle.
#include <cstdio>
#include <cstring>
#include "SolarPhase.h"

static int fehler = 0;
static void pruefe(bool ok, const char* was) { if (!ok) { ++fehler; printf("  FEHLER: %s\n", was); } }

int main() {
  // Jeder Code hat einen eigenen Namen in der Schnittstelle, die Nummern bleiben stabil.
  pruefe(BLE_SOLAR_STORAGE == 5 && BLE_SOLAR_EQUALIZE == 6 && BLE_SOLAR_FAULT == 7 && BLE_SOLAR_STARTING == 8, "neue Nummern");
  for (uint8_t s = 0; s <= 8; ++s)
    for (uint8_t t = s + 1; t <= 8; ++t) {
      pruefe(strcmp(solarphase::json(s), solarphase::json(t)) != 0, "Namen in der Schnittstelle verschieden");
      pruefe(strcmp(solarphase::ui(s), solarphase::ui(t)) != 0, "Namen am Display verschieden");
    }
  pruefe(strcmp(solarphase::json(200), "Aktiv") == 0 && strcmp(solarphase::ui(200), "Aktiv") == 0, "unbekannter Code = Aktiv");

  pruefe(solarphase::ton(BLE_SOLAR_FAULT) == solarphase::Ton::Fehler, "Fehler rot");
  pruefe(solarphase::ton(BLE_SOLAR_BULK) == solarphase::Ton::Laedt && solarphase::ton(BLE_SOLAR_ABSORPTION) == solarphase::Ton::Laedt, "Bulk und Absorption laden");
  pruefe(solarphase::ton(BLE_SOLAR_FLOAT) == solarphase::Ton::Fertig && solarphase::ton(BLE_SOLAR_STORAGE) == solarphase::Ton::Fertig, "Float und Lagerung fertig");
  pruefe(solarphase::ton(BLE_SOLAR_OFFLINE) == solarphase::Ton::Neutral, "Aus neutral");

  if (fehler) { printf("%d Fehler\n", fehler); return 1; }
  printf("OK\n");
  return 0;
}
