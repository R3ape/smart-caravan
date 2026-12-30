#pragma once
// Ordnet die am OneWire-Bus gefundenen DS18B20 den Plaetzen "Aussen" und "Vorzelt" zu.
// Reine Logik ohne Arduino-Bezug, damit sie am Rechner getestet werden kann.
//
// Regeln:
//  * Ein Platz mit gespeicherter ROM-Adresse bekommt genau diesen Fuehler. Fehlt er am Bus, ist das ein Fehler
//    (Kabel ab, Fuehler getauscht) und wird als "fehlt" gemeldet.
//  * Ein Platz OHNE Adresse bekommt ersatzweise den naechsten Fuehler in der Busreihenfolge, der noch frei ist.
//    Gibt es keinen mehr, ist der Platz schlicht nicht belegt. Das ist KEIN Fehler: wer nur einen Fuehler
//    angeschlossen hat, hat eben nur "Aussen".
//  * Eine Zuordnung am Display wird nur verlangt, wenn es mehrere Fuehler gibt und nicht beide Plaetze eine
//    Adresse haben. Bei einem einzelnen Fuehler ist nichts zuzuordnen.
#include <stdint.h>
#include <string.h>

namespace ds18 {

constexpr int8_t KEINER = -1;

struct Plaetze {
  int8_t aussen = KEINER;      // Index in der Liste der gefundenen Fuehler, KEINER = nicht belegt
  int8_t vorzelt = KEINER;
  bool aussenFehlt = false;    // zugeordneter Fuehler ist nicht am Bus
  bool vorzeltFehlt = false;
  bool zuordnungNoetig = false;
};

inline bool leer(const uint8_t rom[8]) {
  for (uint8_t i = 0; i < 8; ++i) if (rom[i]) return false;
  return true;
}

inline int8_t suche(const uint8_t gefunden[][8], uint8_t anzahl, const uint8_t rom[8]) {
  for (uint8_t i = 0; i < anzahl; ++i) if (memcmp(gefunden[i], rom, 8) == 0) return static_cast<int8_t>(i);
  return KEINER;
}

inline Plaetze verteile(const uint8_t gefunden[][8], uint8_t anzahl, const uint8_t romAussen[8], const uint8_t romVorzelt[8]) {
  Plaetze p;
  const bool hatAussen = !leer(romAussen), hatVorzelt = !leer(romVorzelt);
  if (hatAussen) { p.aussen = suche(gefunden, anzahl, romAussen); p.aussenFehlt = p.aussen == KEINER; }
  if (hatVorzelt) { p.vorzelt = suche(gefunden, anzahl, romVorzelt); p.vorzeltFehlt = p.vorzelt == KEINER; }
  auto freier = [&]() -> int8_t {
    for (uint8_t i = 0; i < anzahl; ++i)
      if (static_cast<int8_t>(i) != p.aussen && static_cast<int8_t>(i) != p.vorzelt) return static_cast<int8_t>(i);
    return KEINER;
  };
  if (!hatAussen) p.aussen = freier();
  if (!hatVorzelt) p.vorzelt = freier();
  p.zuordnungNoetig = anzahl >= 2 && !(hatAussen && hatVorzelt);
  return p;
}

}  // namespace ds18
