#pragma once

#include <stdint.h>

// Welche Schreibart fuer die JBD-Abfrage? Entscheidet allein nach den Eigenschaften
// der Kennlinie ff02 und danach, wie lange das BMS schon schweigt.
//
// Frueher ging die Abfrage immer als "Schreiben ohne Bestaetigung" hinaus. Ein BMS,
// dessen ff02 nur "Schreiben mit Bestaetigung" kennt, ignoriert das: Es verbindet sich
// ohne Fehler und antwortet nie ("verbunden, keine Daten").
//
// unanswered = Abfragen seit der letzten gueltigen Antwort. Koennen beide Arten, wird
// nach je drei unbeantworteten Abfragen die Art gewechselt.
inline bool jbdWriteWithResponse(bool canWriteNoResponse, bool canWrite, uint8_t unanswered) {
  if (!canWriteNoResponse) return true;   // nur mit Bestaetigung moeglich
  if (!canWrite) return false;            // nur ohne Bestaetigung moeglich
  return (unanswered / 3) % 2 == 1;       // beides: erst ohne, dann abwechselnd
}
