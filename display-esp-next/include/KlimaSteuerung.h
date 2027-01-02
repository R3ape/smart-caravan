#pragma once
// Klima-Automatik: fuehrt die Regeln aus KlimaAuto.h ueber den IR-Sender aus.
// Nur aus dem loop()-Task benutzen (wie IrSteuerung.h).
#include "KlimaAuto.h"
#include "Telemetry.h"

namespace klimast {

enum class Lage : uint8_t { Aus, KeinSenden, NichtAngelernt, KeinLandstrom, KeinWert, Laeuft, LandstromKnapp };

struct Status {
  bool an = false;
  Lage lage = Lage::Aus;
  klima::Befehl gesendet = klima::Befehl::Nichts;   // zuletzt von der Automatik gesendet
  float innen = NAN, aussen = NAN;
  bool nacht = false;
};

void begin();                      // nach dem Start ist die Automatik aus
void tick(const Telemetry& t);
Status status();
const klima::Einstellung& einstellung();
void setze(const klima::Einstellung& e);
void schalte(bool an);             // aus: die Anlage wird ausgeschaltet
void handbetrieb();                // Nutzer bedient selbst: Automatik aus, nichts senden
uint8_t angelernt();               // Bit je Befehl
void loeschen();

}  // namespace klimast
