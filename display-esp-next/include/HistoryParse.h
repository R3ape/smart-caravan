#pragma once
// Zeilenparser fuer das Messwertprotokoll (/logs/current.csv und Archivdateien).
//
// Ersetzt sscanf mit 13 Gleitkommafeldern je Zeile: das war auf dem ESP32 so
// langsam, dass das Auswerten von sieben Tagen Protokoll (rund 20 000 Zeilen)
// eine halbe bis ganze Minute dauerte und waehrend dessen Anzeige und Weboberflaeche
// standen. Hier wird zuerst nur der Zeitstempel gelesen; Zeilen ausserhalb des
// gewuenschten Fensters (die meisten) kosten damit fast nichts.
//
// Format: uptime;epoch;gueltig;innen;aussen;vorzelt;nick;roll;wasserL;wasserProzent;
//         batterieV;solarW;landstromW[;feuchte;taupunkt;batterieSoc]
// Die letzten drei Felder sind angehaengt und koennen fehlen oder leer sein.

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace historyparse {

struct Zeile {
  unsigned long uptime = 0;
  long long epoch = 0;
  int gueltig = 0;
  float inside = NAN, outside = NAN, awning = NAN, pitch = NAN, roll = NAN;
  float water = NAN, waterPct = NAN, batteryV = NAN, solar = NAN, shore = NAN;
  float batterySoc = NAN;
};

enum class Ergebnis : unsigned char {
  Ok,                 // Zeile gueltig und im Fenster
  AusserhalbFenster,  // Zeitstempel vor von oder nach bis
  Ungueltig,          // beschaedigt, zu kurz oder als ungueltig markiert
};

// "von" und "bis" sind Sekunden seit 1970, beide Grenzen eingeschlossen.
inline Ergebnis lese(const char* s, long long von, long long bis, Zeile& z) {
  if (!s || s[0] < '0' || s[0] > '9') return Ergebnis::Ungueltig;
  char* e = nullptr;
  const char* p = s;
  z.uptime = std::strtoul(p, &e, 10);
  if (e == p || *e != ';') return Ergebnis::Ungueltig;
  p = e + 1;
  z.epoch = std::strtoll(p, &e, 10);
  if (e == p || *e != ';') return Ergebnis::Ungueltig;
  if (z.epoch < von || z.epoch > bis) return Ergebnis::AusserhalbFenster;
  p = e + 1;
  z.gueltig = static_cast<int>(std::strtol(p, &e, 10));
  if (e == p || *e != ';' || !z.gueltig) return Ergebnis::Ungueltig;
  p = e + 1;
  float* ziel[10] = {&z.inside, &z.outside, &z.awning, &z.pitch, &z.roll,
                     &z.water, &z.waterPct, &z.batteryV, &z.solar, &z.shore};
  for (int i = 0; i < 10; ++i) {
    const float v = std::strtof(p, &e);
    if (e == p) return Ergebnis::Ungueltig;
    *ziel[i] = v;
    p = e;
    if (i < 9) {
      if (*p != ';') return Ergebnis::Ungueltig;
      ++p;
    }
  }
  // Angehaengte Felder: der Akkustand ist das letzte, wenn es mindestens 15
  // Trennzeichen gibt (wie bisher: strrchr auf das letzte ';').
  z.batterySoc = NAN;
  int trenner = 12;   // bis hierher sind es 12 Trennzeichen gelesen
  for (const char* q = p; *q; ++q) if (*q == ';') ++trenner;
  if (trenner >= 15) {
    const char* letztes = std::strrchr(p, ';');
    if (letztes && letztes[1] && letztes[1] != '\r' && letztes[1] != '\n')
      z.batterySoc = std::strtof(letztes + 1, nullptr);
  }
  return Ergebnis::Ok;
}

}  // namespace historyparse
