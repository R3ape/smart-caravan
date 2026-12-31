#pragma once
// Speichert die Abfahrts-Checkliste im Flash (nur bei Aenderungen) und liefert JSON.
// Nur aus dem loop()-Task benutzen.
#include <Arduino.h>
#include "Checkliste.h"
#include "Telemetry.h"

namespace checkliste {

void begin();
void tick(const Telemetry& t);      // Zustand des Landstroms nachfuehren
const check::Liste& liste();
bool hake(const char* id, bool wert);
bool blende(const char* id, bool versteckt);
bool neu(const char* name);
bool loesche(const char* id);
void zuruecksetzen();
const char* stromHinweis(const check::Punkt& p);   // deutscher Text oder ""
String json();
void loeschen();                    // Werkseinstellungen

}  // namespace checkliste
