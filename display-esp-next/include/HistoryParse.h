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
//         batterieV;solarW;landstromW[;feuchte;taupunkt;batterieSoc;druck;co2]
// Die letzten fuenf Felder sind angehaengt und koennen fehlen oder leer sein. Sie werden nach
// ihrer Stelle gelesen, nicht als "letztes Feld": sonst hielte eine Zeile mit Druckspalte den
// Druck fuer den Akkustand. Der Druck ist der Wert vor Ort in hPa (nicht auf Meereshoehe).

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
  float pressure = NAN;     // hPa vor Ort
  float co2 = NAN;          // ppm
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
  // Angehaengte Felder nach Stelle: feuchte, taupunkt, batterieSoc, druck. Ein leeres
  // Feld bleibt NAN. Feuchte und Taupunkt werden hier nicht gebraucht.
  z.batterySoc = NAN; z.pressure = NAN; z.co2 = NAN;
  int feld = 0;
  while (*p == ';' && feld < 5) {
    ++p;
    const char* ende = p;
    while (*ende && *ende != ';' && *ende != '\r' && *ende != '\n') ++ende;
    if (ende != p) {
      if (feld == 2) z.batterySoc = std::strtof(p, nullptr);
      else if (feld == 3) z.pressure = std::strtof(p, nullptr);
      else if (feld == 4) z.co2 = std::strtof(p, nullptr);
    }
    p = ende; ++feld;
  }
  return Ergebnis::Ok;
}

}  // namespace historyparse
