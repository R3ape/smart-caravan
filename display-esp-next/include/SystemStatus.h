#pragma once

#include <stdint.h>
#include "Telemetry.h"

// Zentrales, zustandsbasiertes Status-Modell fuer das Smart-Caravan-Display.
//
// Warum zustandsbasiert (Poll) statt ereignisbasiert (Popups)?
// Ein Sensor, der jede Sekunde fehlschlaegt, darf keine Popup-Flut ausloesen.
// computeSystemStatus() leitet den Status jedes Moduls in JEDEM UI-Takt frisch
// aus dem Telemetrie-Snapshot ab. Dadurch ist die Deduplizierung inhaerent:
// es gibt genau EINEN aktuellen Status pro Modul, kein Ereignis-Spam. Die
// Funktion ist rein (keine Globals, keine Allokation, kein Arduino-String) und
// damit gut testbar und aus jedem Task gefahrlos aufrufbar.

// Vom Nutzer aktivier-/deaktivierbare Module. Reihenfolge == Bit-Position in der
// moduleEnabled-Maske (siehe DeviceApi deviceModulesMask()). NIE umsortieren
// ohne Config-Migration, sonst verschieben sich gespeicherte Aktiv-Flags.
enum class Module : uint8_t {
  Inside = 0,   // Innentemperatur (BME280)
  Outside,      // Aussentemperatur (DS18B20)
  Awning,       // Vorzelttemperatur (DS18B20)
  Water,        // Frischwassertank
  Level,        // Digitale Wasserwaage (BNO055)
  Bms,          // JBD-BMS (Batterie)
  Victron,      // Victron Solar (BLE / VE.Direct)
  Shore,        // Landstrom (Shelly)
  Gas,          // Gaswaage (HX711)
  COUNT
};
constexpr uint8_t kModuleCount = static_cast<uint8_t>(Module::COUNT);
constexpr uint16_t kAllModulesMask = (1u << kModuleCount) - 1u;  // alle aktiv

inline uint16_t moduleBit(Module m) { return 1u << static_cast<uint8_t>(m); }
inline bool moduleEnabled(uint16_t mask, Module m) { return (mask & moduleBit(m)) != 0; }

const char* moduleName(Module m);  // UI-Anzeigename (DE), z.B. "Aussentemperatur"

// Zustand eines einzelnen Moduls. Deckt die im Lastenheft geforderten Faelle ab.
enum class ModState : uint8_t {
  Disabled = 0,  // vom Nutzer deaktiviert -> keine Abfrage, kein Fehler
  Init,          // startet / noch keine Daten
  Ok,            // liefert gueltige Daten
  Stale,         // zuletzt gueltig, aber Daten veralten (Link instabil)
  Offline,       // Sensor/Geraet nicht erreichbar
  InvalidData,   // erreichbar, aber Wert unplausibel (z.B. DS18B20 -127 degC)
  Error          // sonstiger Fehler
};

// Schweregrad fuer die zusammengefasste Dashboard-Anzeige. Sparsam mit Critical.
enum class Severity : uint8_t { Ok = 0, Info, Warning, Error, Critical };

// Heartbeat-Auswertung des Gesamtlinks zum Sensor-ESP (1-Hz-Sender).
enum class LinkState : uint8_t { Offline = 0, Unstable, Online };

// Heartbeat-Schwellen an die tatsaechliche 1-Hz-Senderate angepasst:
// bis 3 s = online, 3..10 s = instabil (einzelne Pakete verloren), ab 10 s offline.
constexpr uint32_t kLinkUnstableMs = 3000;
constexpr uint32_t kLinkOfflineMs = 10000;

struct ModuleStatus {
  Module id;
  ModState state;
  Severity severity;
  const char* message;   // menschenlesbar (DE), statisches Literal
};

struct SystemStatusReport {
  ModuleStatus modules[kModuleCount];
  uint8_t count;               // == kModuleCount
  Severity overall;            // hoechster Schweregrad ueber alle aktiven Module
  LinkState link;              // Heartbeat zum Sensor-ESP
  uint32_t sensorAgeMs;        // Alter des letzten Telemetrie-Pakets
  bool simulation;             // Demo-Daten aktiv?
};

const char* modStateName(ModState s);   // kurzer Statustext (DE)
const char* severityName(Severity s);   // "OK"/"Info"/"Warnung"/"Fehler"/"Kritisch"
const char* linkStateName(LinkState s);

// Autarkes Stehen: ein nicht erreichbarer Landstrom-Shelly ist dann nur ein Hinweis.
void setzeShellyOptional(bool an);
// Kern: leitet aus Telemetrie + Aktiv-Maske + aktueller Zeit den Gesamtstatus ab.
// nowMs = millis(). enabledMask = deviceModulesMask().
SystemStatusReport computeSystemStatus(const Telemetry& t, uint16_t enabledMask, uint32_t nowMs);
