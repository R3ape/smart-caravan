// Prueft die Plausibilitaetspruefung aller Module (display-esp-next/src/SystemStatus.cpp):
// unplausible Werte setzen den Zustand "Ungueltig" MIT konkretem Grund, die Totzone des
// Wassersensors ist ein Hinweis (Info) und kein Fehler. Die Grenzen stammen aus der
// Aufgabenbeschreibung (BMS-Spannung 10 bis 16 V usw.), nicht aus dem Code abgeleitet.
#include <cstdio>
#include <cstring>
#include <cmath>
#include "SystemStatus.h"
#include "BleLink.h"

static int fehler = 0;
#define PRUEFE(bed, was) do { if (bed) printf("  ok  %s\n", was); \
  else { printf("  FEHLER %s  (Zeile %d)\n", was, __LINE__); ++fehler; } } while (0)

static const uint32_t JETZT = 100000;

// Ein gesunder Sensor: alle Module online, alle Werte im ueblichen Bereich.
static Telemetry gesund() {
  Telemetry t;
  t.sensorOnline = true; t.lastSensorMs = JETZT; t.moduleOnline = 0xFF;
  t.insideC = 21.0F; t.humidity = 45.0F; t.pressure = 1013.0F; t.outsideC = 10.0F; t.awningC = 12.0F;
  t.rollMm = 3.0F; t.pitchMm = -2.0F; t.rollDeg = 0.2F; t.pitchDeg = -0.1F;
  t.waterPercent = 50.0F; t.waterLiters = 60.0F; t.waterDistanceMm = 300.0F;
  t.batteryV = 13.2F; t.batterySoc = 80.0F; t.batteryA = -5.0F;
  t.solarW = 120.0F; t.solarPvV = 30.0F; t.solarBattV = 13.3F;
  t.shoreConfigured = true; t.shoreOnline = true; t.shoreW = 100.0F; t.shoreVoltage = 230.0F;
  t.gasKgKnown = true; t.gasPercent = 60.0F; t.gasKg = 7.0F;
  return t;
}
static ModuleStatus status(const Telemetry& t, Module m) {
  return computeSystemStatus(t, kAllModulesMask, JETZT).modules[static_cast<int>(m)];
}
static bool ungueltig(const Telemetry& t, Module m, const char* grund) {
  const ModuleStatus s = status(t, m);
  const bool ok = s.state == ModState::InvalidData && strcmp(s.message, grund) == 0;
  if (!ok) printf("       Ist: Zustand %s, Text \"%s\"  Erwartet: Ungueltig, \"%s\"\n", modStateName(s.state), s.message, grund);
  return ok;
}

int main() {
  // --- Ausgangslage -------------------------------------------------------------
  {
    const Telemetry t = gesund();
    bool alleOk = true;
    for (int i = 0; i < kModuleCount; ++i) if (status(t, static_cast<Module>(i)).state != ModState::Ok) alleOk = false;
    PRUEFE(alleOk, "gesunde Werte: alle neun Module sind OK");
  }

  // --- Temperaturen ---------------------------------------------------------------
  { Telemetry t = gesund(); t.outsideC = -127.0F;
    PRUEFE(ungueltig(t, Module::Outside, "Temperatur außerhalb -50 bis 125 °C"), "Aussen -127 °C (DS18B20-Busfehler): ungueltig mit Grund");
    PRUEFE(status(t, Module::Awning).state == ModState::Ok, "  ... das Vorzelt daneben bleibt unberuehrt"); }
  { Telemetry t = gesund(); t.awningC = NAN;
    PRUEFE(ungueltig(t, Module::Awning, "kein Messwert"), "Vorzelt ohne Zahl: 'kein Messwert'"); }
  { Telemetry t = gesund(); t.insideC = 130.0F;
    PRUEFE(ungueltig(t, Module::Inside, "Temperatur außerhalb -50 bis 125 °C"), "Innen 130 °C: ungueltig"); }

  // --- Luftfeuchte und Luftdruck (gehoeren zum Innen-Chip) ---------------------------
  { Telemetry t = gesund(); t.humidity = 120.0F;
    PRUEFE(ungueltig(t, Module::Inside, "Luftfeuchte außerhalb 0 bis 100 %"), "Feuchte 120 %: Innen ungueltig"); }
  { Telemetry t = gesund(); t.humidity = 0.0F;
    PRUEFE(status(t, Module::Inside).state == ModState::Ok, "Feuchte 0 % ist zulaessig (Grenze 0 bis 100)"); }
  { Telemetry t = gesund(); t.pressure = 5.0F;
    PRUEFE(ungueltig(t, Module::Inside, "Luftdruck außerhalb 300 bis 1100 hPa"), "Druck 5 hPa: Innen ungueltig"); }
  { Telemetry t = gesund(); t.pressure = 0.0F;
    PRUEFE(status(t, Module::Inside).state == ModState::Ok, "Druck 0 heisst 'nicht vorhanden' (BMP/BME noch ohne Wert), kein Fehler"); }

  // --- Wassertank ----------------------------------------------------------------------
  { Telemetry t = gesund(); t.waterPercent = 150.0F;
    PRUEFE(ungueltig(t, Module::Water, "Füllstand außerhalb 0 bis 100 %"), "Wasser 150 %: ungueltig"); }
  { Telemetry t = gesund(); t.waterPercent = NAN;
    PRUEFE(ungueltig(t, Module::Water, "kein Messwert"), "Wasser ohne Zahl: 'kein Messwert'"); }
  { Telemetry t = gesund(); t.waterDistanceMm = 5000.0F;
    PRUEFE(ungueltig(t, Module::Water, "Abstand über 3000 mm"), "Abstand 5000 mm: ungueltig"); }
  // Totzone: 100 % mit Rohentfernung unter 30 mm = Hinweis, kein Fehler.
  { Telemetry t = gesund(); t.waterPercent = 100.0F; t.waterDistanceMm = 18.0F;
    const ModuleStatus s = status(t, Module::Water);
    PRUEFE(s.state == ModState::Ok && s.severity == Severity::Info && strcmp(s.message, "Totzone: Füllstand gilt als voll") == 0,
           "Totzone (100 %, 18 mm): Zustand OK, Hinweis 'Totzone: Fuellstand gilt als voll' (Info)"); }
  { Telemetry t = gesund(); t.waterPercent = 100.0F; t.waterDistanceMm = 0.0F;
    PRUEFE(strcmp(status(t, Module::Water).message, "Totzone: Füllstand gilt als voll") == 0, "Totzone auch bei Rohentfernung 0 (Modul meldet nichts)"); }
  { Telemetry t = gesund(); t.waterPercent = 100.0F; t.waterDistanceMm = 44.0F;
    const ModuleStatus s = status(t, Module::Water);
    PRUEFE(s.state == ModState::Ok && s.severity == Severity::Ok && strcmp(s.message, "OK") == 0, "voll bei 44 mm (normal gemessen): kein Hinweis"); }
  { Telemetry t = gesund(); t.waterPercent = 100.0F; t.waterDistanceMm = 18.0F; t.moduleOnline &= ~BLE_ONLINE_TANK;
    PRUEFE(status(t, Module::Water).state == ModState::Offline, "Tank-Bit fehlt: Offline hat Vorrang vor dem Totzonen-Hinweis"); }

  // --- Neigung ---------------------------------------------------------------------------
  { Telemetry t = gesund(); t.pitchDeg = 60.0F;
    PRUEFE(ungueltig(t, Module::Level, "Neigung über 45°"), "Neigung 60 Grad: ungueltig"); }
  { Telemetry t = gesund(); t.rollMm = NAN;
    PRUEFE(ungueltig(t, Module::Level, "kein Messwert"), "Wasserwaage ohne Zahl: 'kein Messwert'"); }

  // --- Batterie ---------------------------------------------------------------------------
  { Telemetry t = gesund(); t.batteryV = 17.0F;
    PRUEFE(ungueltig(t, Module::Bms, "Spannung außerhalb 10 bis 16 V"), "Batterie 17 V: ungueltig"); }
  { Telemetry t = gesund(); t.batteryV = 16.0F;
    PRUEFE(status(t, Module::Bms).state == ModState::Ok, "Batterie 16 V (Grenze) ist noch gueltig"); }
  { Telemetry t = gesund(); t.batteryV = 9.0F;
    PRUEFE(ungueltig(t, Module::Bms, "Spannung außerhalb 10 bis 16 V"), "Batterie 9 V: ungueltig"); }
  { Telemetry t = gesund(); t.batteryV = 10.0F;
    PRUEFE(status(t, Module::Bms).state == ModState::Ok, "Batterie 10 V (Grenze) ist noch gueltig"); }
  { Telemetry t = gesund(); t.batterySoc = 120.0F;
    PRUEFE(ungueltig(t, Module::Bms, "Ladestand außerhalb 0 bis 100 %"), "Ladestand 120 %: ungueltig"); }
  { Telemetry t = gesund(); t.batteryA = -600.0F;
    PRUEFE(ungueltig(t, Module::Bms, "Strom über 500 A"), "Strom -600 A (Betrag ueber 500): ungueltig"); }

  // --- Solar -------------------------------------------------------------------------------
  { Telemetry t = gesund(); t.solarW = -5.0F;
    PRUEFE(ungueltig(t, Module::Victron, "Leistung außerhalb 0 bis 10000 W"), "Solar -5 W: ungueltig"); }
  { Telemetry t = gesund(); t.solarPvV = 300.0F;
    PRUEFE(ungueltig(t, Module::Victron, "Panelspannung außerhalb 0 bis 250 V"), "Panelspannung 300 V: ungueltig"); }
  { Telemetry t = gesund(); t.solarBattV = 17.0F;
    PRUEFE(ungueltig(t, Module::Victron, "Batteriespannung außerhalb 10 bis 16 V"), "Solar-Batteriespannung 17 V: ungueltig"); }

  // --- Landstrom --------------------------------------------------------------------------
  { Telemetry t = gesund(); t.shoreW = 9000.0F;
    PRUEFE(ungueltig(t, Module::Shore, "Leistung außerhalb 0 bis 8000 W"), "Landstrom 9000 W: ungueltig"); }
  { Telemetry t = gesund(); t.shoreVoltage = 400.0F;
    PRUEFE(ungueltig(t, Module::Shore, "Netzspannung außerhalb 150 bis 280 V"), "Netzspannung 400 V: ungueltig"); }
  { Telemetry t = gesund(); t.shoreVoltage = 0.0F;
    PRUEFE(status(t, Module::Shore).state == ModState::Ok, "Netzspannung 0 = unbekannt (Shelly meldet sie nicht), kein Fehler"); }

  // --- Gas ----------------------------------------------------------------------------------
  { Telemetry t = gesund(); t.gasPercent = 150.0F;
    PRUEFE(ungueltig(t, Module::Gas, "Füllstand außerhalb 0 bis 100 %"), "Gas 150 %: ungueltig"); }
  { Telemetry t = gesund(); t.gasKg = 80.0F;
    PRUEFE(ungueltig(t, Module::Gas, "Gasmenge außerhalb 0 bis 60 kg"), "Gas 80 kg: ungueltig"); }

  // --- Abgeschaltete Module werden nicht bewertet --------------------------------------------
  { Telemetry t = gesund(); t.batteryV = 80.0F;
    const uint16_t ohneBms = kAllModulesMask & ~moduleBit(Module::Bms);
    const ModuleStatus s = computeSystemStatus(t, ohneBms, JETZT).modules[static_cast<int>(Module::Bms)];
    PRUEFE(s.state == ModState::Disabled, "abgeschaltetes Modul bleibt 'Deaktiviert', auch mit schlechten Werten"); }

  printf(fehler ? "\n%d FEHLER\n" : "\nOK\n", fehler);
  return fehler ? 1 : 0;
}
