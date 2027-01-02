#pragma once
// Verbindet die Warnliste (Warnungen.h) mit den Messwerten, speichert den Zustand und liefert
// Texte und JSON. Nur aus dem loop()-Task benutzen (dort laufen Anzeige und Webserver).
#include <Arduino.h>
#include "Telemetry.h"
#include "WarnRegeln.h"
#include "Warnungen.h"

namespace warnz {

struct Text {
  char titel[64];
  char tat[128];      // kurze Handlungsanweisung
  char detail[192];   // Zusatz, kann leer sein
};

struct Einstellungen {
  bool tankAussen = false;                       // "Tank liegt": innen ist Standard
  float frostHinweisC = 3.0F;                    // Aussentemperatur
  float frostWarnungC = 3.0F;                    // massgebliche Temperatur
  float frostAlarmC = 1.0F;
  int absicherungA = warnregel::kAbsicherungStandard;
  bool autark = false;                           // "Autarkes Stehen": Shelly offline ist keine Meldung
};
constexpr float kFrostMinC = -10.0F, kFrostMaxC = 10.0F;

const Einstellungen& einstellungen();
bool setzeEinstellungen(const Einstellungen& e);   // false = Wert ausserhalb des Bereichs
float landstromStromA(const Telemetry& t);         // NAN ohne gueltige Daten vom Shelly
float landstromFreiW(const Telemetry& t);

void begin();
void tick(const Telemetry& t);           // etwa einmal je Sekunde
const warn::Liste& liste();
uint32_t listenId();                     // Kennung aus /api/warnings
bool quittiere(warn::Id id);
void text(warn::Id id, const Telemetry& t, Text& out);   // in der eingestellten Sprache
const char* kurzname(warn::Id id);        // deutscher Name der Pruefung (Schluessel fuer tr())
String json(const Telemetry& t);
void loeschen();                         // Werkseinstellungen

}  // namespace warnz
