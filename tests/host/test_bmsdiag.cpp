// Prueft die drei Bausteine gegen "BMS/Victron liefert keine Daten":
//  - Schreibart der JBD-Abfrage nach den Eigenschaften der Kennlinie,
//  - Victron-Datensatzerkennung (auch Geraete ausserhalb der Familie A0xx),
//  - Klartexte zu den Ursachencodes samt Uebersetzung in allen Sprachen.
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include "BleLink.h"
#include "JbdWrite.h"
#include "VictronRecord.h"
#include "PeripheralDiag.h"
#include "I18n.h"

static int fehler = 0;
static void pruefe(bool ok, const char* was) { if (!ok) { ++fehler; printf("  FEHLER: %s\n", was); } }

int main() {
  // --- Schreibart ---
  for (uint8_t u = 0; u < 20; ++u) {
    pruefe(jbdWriteWithResponse(false, true, u) == true,  "nur Schreiben mit Bestaetigung: immer mit Bestaetigung");
    pruefe(jbdWriteWithResponse(true, false, u) == false, "nur Schreiben ohne Bestaetigung: nie mit Bestaetigung");
  }
  for (uint8_t u = 0; u < 3; ++u)  pruefe(!jbdWriteWithResponse(true, true, u), "beides: zuerst ohne Bestaetigung");
  for (uint8_t u = 3; u < 6; ++u)  pruefe(jbdWriteWithResponse(true, true, u),  "beides: nach 3 Fehlversuchen mit Bestaetigung");
  for (uint8_t u = 6; u < 9; ++u)  pruefe(!jbdWriteWithResponse(true, true, u), "beides: danach wieder ohne");
  pruefe(!jbdWriteWithResponse(true, true, 0), "bisheriges Verhalten (ohne Bestaetigung) bleibt der Start");

  // --- Victron-Datensatz ---
  uint8_t a060[24] = {0x10, 0x02, 0x60, 0xA0, 0x01, 0x11, 0x22, 0xAB};   // MPPT 100/20 48V
  uint8_t a197[24] = {0x10, 0x02, 0x97, 0xA1, 0x01, 0x11, 0x22, 0xAB};   // Bluetooth-Dongle, eigene Kennung
  uint8_t a042[24] = {0x10, 0x02, 0x42, 0xA0, 0x01, 0x11, 0x22, 0xAB};
  pruefe(victronIsSolarRecord(a060, sizeof(a060)), "A060 erkannt");
  pruefe(victronIsSolarRecord(a042, sizeof(a042)), "A042 erkannt");
  pruefe(victronIsSolarRecord(a197, sizeof(a197)), "Datensatz mit Kennung A197 wird nicht mehr verworfen");
  uint8_t batt[24] = {0x10, 0x02, 0x60, 0xA0, 0x02, 0x11, 0x22, 0xAB};   // Datensatzart 2 = Batteriewaechter
  pruefe(!victronIsSolarRecord(batt, sizeof(batt)), "anderer Datensatz (Batteriewaechter) wird abgelehnt");
  uint8_t fremd[24] = {0x11, 0x02, 0x60, 0xA0, 0x01};
  pruefe(!victronIsSolarRecord(fremd, sizeof(fremd)), "falscher Vorspann wird abgelehnt");
  pruefe(!victronIsSolarRecord(a060, 19), "zu kurzer Datensatz wird abgelehnt");

  // --- Klartexte ---
  std::set<std::string> gesehen;
  for (uint8_t c = BMS_DIAG_NOT_SEEN; c <= BMS_DIAG_PASSWORD_WRONG; ++c) {
    const char* t = peripheralDiagText(BLE_DEV_BMS, c);
    pruefe(t && *t, "jeder BMS-Code hat einen Text");
    if (t) pruefe(gesehen.insert(t).second, "BMS-Texte sind verschieden");
  }
  for (uint8_t c = SOLAR_DIAG_KEY_MISSING; c <= SOLAR_DIAG_TIMEOUT; ++c) {
    const char* t = peripheralDiagText(BLE_DEV_VICTRON, c);
    pruefe(t && *t, "jeder Victron-Code hat einen Text");
    if (t) pruefe(gesehen.insert(t).second, "Victron-Texte sind verschieden");
  }
  pruefe(peripheralDiagText(BLE_DEV_BMS, 0) == nullptr, "Code 0 = kein Grund (auch bei aelterem Sensor)");
  pruefe(peripheralDiagText(BLE_DEV_BMS, 200) == nullptr, "unbekannter BMS-Code = kein Grund");
  pruefe(peripheralDiagText(BLE_DEV_VICTRON, 200) == nullptr, "unbekannter Victron-Code = kein Grund");
  pruefe(peripheralDiagText(BLE_DEV_MOPEKA, 1) == nullptr, "andere Rolle = kein Grund");

  // Uebersetzung: in Englisch und Niederlaendisch darf kein deutscher Text mehr stehen.
  gesehen.insert("Keine Daten.");
  for (const auto& de : gesehen) {
    for (uint8_t lang : {LANG_EN, LANG_NL}) {
      i18nSetLanguage(lang);
      pruefe(strcmp(tr(de.c_str()), de.c_str()) != 0, ("uebersetzt? " + de).c_str());
    }
  }
  i18nSetLanguage(LANG_DE);
  pruefe(sizeof(BleTelemetry) == 180, "Telemetrie bleibt 180 Byte");

  if (fehler) { printf("%d Fehler\n", fehler); return 1; }
  printf("ok\n");
  return 0;
}
