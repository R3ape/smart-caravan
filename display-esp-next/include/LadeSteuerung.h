#pragma once
// Ladesteuerung: schaltet den Shelly-Plug am Ladegeraet nach den Regeln aus Ladeautomatik.h.
// Der Plug ist ein EIGENES Geraet - der Landstrom-Shelly (Gesamtverbrauch) wird nie geschaltet.
//
// Netzzugriffe laufen nur in tick() (Sensor-Task). Alle anderen Funktionen duerfen aus dem
// loop()-Task (Anzeige, Webserver) gerufen werden und blockieren nicht.
#include <Arduino.h>
#include "Ladeautomatik.h"
#include "Telemetry.h"

namespace ladest {

constexpr int kMaxFunde = 6;

struct Fund {
  char ip[16];
  char id[40];
  char typ[24];      // "app" aus /shelly, z. B. "PlugMG3"
  bool schaltbar;    // Generation 2+, kann schalten und messen
  bool istLandstrom; // ist als Landstromzaehler eingetragen
};

struct Status {
  bool eingerichtet = false, bestaetigt = false;
  char ip[16] = "", id[40] = "", typ[24] = "";
  bool online = false, falschesGeraet = false, passwort = false, plugAn = false;
  float watt = NAN, maxW = 0;
  bool sollAn = true;
  lade::Grund grund = lade::Grund::Aus;
  lade::Befund befund = lade::Befund::Unbekannt;   // erst nach 5 Minuten "laedt nicht" / "Verbrauch"
  bool bmsGueltig = false;
  float soc = NAN;
  bool sucht = false, testet = false, testFertig = false;
  lade::Profil profil = lade::Profil::Aus;
  uint8_t eigenMin = 30, eigenMax = 100;
  bool vollAuto = true, vollJetzt = false;
  uint16_t tageSeitVoll = 0;
  uint32_t abfahrt = 0;          // Unix-Zeit, 0 = keine
  uint8_t abfahrtZiel = 90;
  uint32_t ladenAb = 0;          // Pause: voraussichtlich wieder laden (Unix-Zeit, 0 = unbekannt)
};

void begin();
void tick(const Telemetry& t);        // Sensor-Task, etwa alle 500 ms
Status status();
int funde(Fund* ziel, int max);

void sucheAnfordern();
// Nur ein schaltbarer Fund. Den Landstrom-Shelly nur mit vomLandstrom (Nutzer hat bestaetigt).
bool zuweisen(const char* ip, bool vomLandstrom = false);
// Diesen Shelly als Landstromzaehler eintragen; war er der Ladegeraet-Plug, ist er das nicht mehr.
bool setzeLandstrom(const char* ip);
void entfernen();                     // Plug wird vorher eingeschaltet
bool testStarten();                   // 8 s aus, dann wieder an
bool bestaetigen();                   // Nutzer hat gesehen, dass das Ladegeraet reagiert
bool setzeProfil(int p);              // ausser "Aus" erst nach bestaetigtem Test
void setzeEigenes(int min, int max);
void setzeVollAuto(bool an);
void setzeVollJetzt(bool an);
void setzeAbfahrt(uint32_t epoche, int ziel);   // epoche 0 = keine Abfahrt
bool istLadePlug(const char* ipOderId);   // fuer die Landstrom-Suche
String json();
void loeschen();                      // Werkseinstellungen

}  // namespace ladest
