// Prueft die Paketauswertung des Wasserstand-Moduls A02YYUW (sensor-esp/include/WaterFrame.h)
// OHNE Hardware. Die Pruefsummen sind unabhaengig von Hand gerechnet (siehe Kommentare),
// nicht aus dem Code abgeleitet.
#include <cstdio>
#include <cstdint>
#include "WaterFrame.h"

static int fehler = 0;
#define PRUEFE(bed, was) do { if (bed) printf("  ok  %s\n", was); \
  else { printf("  FEHLER %s  (Zeile %d)\n", was, __LINE__); ++fehler; } } while (0)

using namespace waterframe;

// Ein Paket fuer eine Entfernung; die Summe wird hier unabhaengig vom Pruefcode gebildet.
static void paket(uint8_t f[4], uint16_t mm) {
  f[0] = 0xFF; f[1] = static_cast<uint8_t>(mm >> 8); f[2] = static_cast<uint8_t>(mm & 0xFF);
  f[3] = static_cast<uint8_t>((0xFF + f[1] + f[2]) & 0xFF);
}

static Result einspeisen(Stream& s, const uint8_t* b, int n, uint16_t lo, uint16_t hi, uint16_t& mm) {
  Result letzte = Result::None;
  for (int i = 0; i < n; ++i) { const Result r = s.feed(b[i], lo, hi, mm); if (r != Result::None) letzte = r; }
  return letzte;
}

int main() {
  uint16_t mm = 0;

  // --- Einzelne Pakete, Handrechnung -----------------------------------------
  // 44 mm = 0x002C: Summe 0xFF + 0x00 + 0x2C = 0x12B -> 0x2B
  { const uint8_t f[4] = {0xFF, 0x00, 0x2C, 0x2B};
    PRUEFE(classify(f, 30, 3000, mm) == Result::Ok && mm == 44, "44 mm: Summe 0x2B stimmt, Wert 44"); }
  // 30 mm = 0x001E: 0xFF + 0x1E = 0x11D -> 0x1D  (genau die Untergrenze gilt noch)
  { const uint8_t f[4] = {0xFF, 0x00, 0x1E, 0x1D};
    PRUEFE(classify(f, 30, 3000, mm) == Result::Ok && mm == 30, "30 mm = Untergrenze wird angenommen"); }
  // 29 mm = 0x001D: 0xFF + 0x1D = 0x11C -> 0x1C
  { const uint8_t f[4] = {0xFF, 0x00, 0x1D, 0x1C};
    PRUEFE(classify(f, 30, 3000, mm) == Result::TooClose, "29 mm liegt in der Totzone"); }
  // 3000 mm = 0x0BB8: 0xFF + 0x0B + 0xB8 = 0x1C2 -> 0xC2;  3001 = 0x0BB9 -> 0xC3
  { const uint8_t f[4] = {0xFF, 0x0B, 0xB8, 0xC2};
    PRUEFE(classify(f, 30, 3000, mm) == Result::Ok && mm == 3000, "3000 mm = Obergrenze wird angenommen"); }
  { const uint8_t f[4] = {0xFF, 0x0B, 0xB9, 0xC3};
    PRUEFE(classify(f, 30, 3000, mm) == Result::TooFar, "3001 mm ist zu weit"); }
  { const uint8_t f[4] = {0xFF, 0x00, 0x2C, 0x00};
    PRUEFE(classify(f, 30, 3000, mm) == Result::Checksum, "falsche Summe wird als Stoerung erkannt"); }

  // --- Der Fehlerfall vom Geraet: Wasserspiegel bei ca. 44 mm ------------------
  // Werte schwanken um +-1 cm. Mit der alten Grenze 40 haetten 38, 36 und 35 als Fehler gegolten.
  {
    const uint16_t reihe[] = {38, 44, 36, 47, 41, 35, 44, 39};
    int altFehler = 0, neuFehler = 0;
    for (uint16_t w : reihe) {
      uint8_t f[4]; paket(f, w);
      if (classify(f, 40, 3000, mm) != Result::Ok) ++altFehler;   // alte Grenze
      if (classify(f, 30, 3000, mm) != Result::Ok) ++neuFehler;   // neue Grenze
    }
    PRUEFE(altFehler == 4, "alte Grenze 40: 38, 36, 35, 39 waeren verworfen worden (4 von 8)");
    PRUEFE(neuFehler == 0, "neue Grenze 30: alle 8 Schwankungswerte um 44 mm gelten");
  }

  // --- Byte-Strom: Paketsynchronisation ----------------------------------------
  {
    Stream s;
    const uint8_t strom[] = {0x12, 0x34, 0xFF, 0x00, 0x2C, 0x2B};   // zwei Byte Muell, dann 44 mm
    PRUEFE(einspeisen(s, strom, 6, 30, 3000, mm) == Result::Ok && mm == 44, "Muell vor dem Paket wird uebersprungen");
  }
  {
    Stream s;
    uint8_t a[4], b[4]; paket(a, 52); paket(b, 47);
    uint8_t strom[8]; for (int i = 0; i < 4; ++i) { strom[i] = a[i]; strom[4 + i] = b[i]; }
    int ok = 0; uint16_t letzter = 0;
    for (int i = 0; i < 8; ++i) { if (s.feed(strom[i], 30, 3000, mm) == Result::Ok) { ++ok; letzter = mm; } }
    PRUEFE(ok == 2 && letzter == 47, "zwei Pakete hintereinander ergeben zwei Werte (52, dann 47)");
  }
  {
    Stream s;
    const uint8_t schlecht[] = {0xFF, 0x00, 0x2C, 0x00};   // falsche Summe
    PRUEFE(einspeisen(s, schlecht, 4, 30, 3000, mm) == Result::Checksum, "Stoerpaket wird gemeldet");
    const uint8_t gut[] = {0xFF, 0x00, 0x2C, 0x2B};
    PRUEFE(einspeisen(s, gut, 4, 30, 3000, mm) == Result::Ok && mm == 44, "danach laeuft der Strom normal weiter");
  }

  // --- Karenzzeit: Offline erst nach 5 s ohne gueltiges Paket -------------------
  PRUEFE(!timedOut(0), "0 ms: nicht abgelaufen");
  PRUEFE(!timedOut(5000), "5000 ms: genau die Karenzzeit, noch nicht abgelaufen");
  PRUEFE(timedOut(5001), "5001 ms: abgelaufen");

  // --- Zustand: online / unplausibel / offline ------------------------------------
  // Zeiten in ms. kGraceMs = 5000: so lange zaehlt der letzte gueltige Wert bzw. das letzte Lebenszeichen.
  {
    Health h;
    PRUEFE(h.state(0) == State::Waiting, "noch nichts empfangen: wartet");
    h.onResult(Result::Ok, 1000);
    PRUEFE(h.state(1000) == State::Valid, "gueltiger Wert: Valid");
    PRUEFE(h.state(6000) == State::Valid, "5000 ms nach dem Wert (Grenze): noch Valid");
    PRUEFE(h.state(6001) == State::Offline, "5001 ms ohne jedes Paket: Offline");
  }
  // VOLLER TANK: der Sensor liefert nur noch Werte in der Totzone (TooClose), alle 100 ms.
  // Die Zustaende werden in zeitlicher Reihenfolge geprueft, waehrend die Pakete eintreffen.
  {
    Health h;
    h.onResult(Result::Ok, 0);
    bool in5s = true, nach5s = true, nieOffline = true;
    State bei30 = State::Waiting, bei60 = State::Waiting;
    for (uint32_t t2 = 100; t2 <= 60000; t2 += 100) {
      h.onResult(Result::TooClose, t2);
      const State s = h.state(t2);
      if (t2 <= 5000 && s != State::Valid) in5s = false;
      if (t2 > 5000 && s != State::Implausible) nach5s = false;
      if (s == State::Offline) nieOffline = false;
      if (t2 == 30000) bei30 = s;
      if (t2 == 60000) bei60 = s;
    }
    PRUEFE(in5s, "voller Tank: in den ersten 5 s zaehlt noch der letzte gute Wert (Valid)");
    PRUEFE(nach5s, "voller Tank: ab 5,1 s durchgehend unplausibel");
    PRUEFE(nieOffline, "voller Tank: in 60 s nicht ein einziges Mal Offline");
    PRUEFE(bei30 == State::Implausible && bei60 == State::Implausible, "voller Tank nach 30 s und 60 s: weiter unplausibel");
    PRUEFE(h.lastBad() == Result::TooClose, "gemeldeter Grund: zu nah");
    // Sensor verstummt nach dem letzten Lebenszeichen bei 60000.
    PRUEFE(h.state(65000) == State::Implausible, "Sensor verstummt: 5000 ms nach dem letzten Lebenszeichen noch unplausibel");
    PRUEFE(h.state(65001) == State::Offline, "5001 ms ohne Lebenszeichen: jetzt wirklich Offline");
    h.onResult(Result::Ok, 70000);
    PRUEFE(h.state(70000) == State::Valid, "ein gueltiger Wert bringt sofort wieder Valid");
    PRUEFE(h.lastBad() == Result::None, "nach einem guten Paket ist kein Fehlergrund mehr gemerkt");
  }
  // Beim ersten Einschalten liefert der Sensor sofort nur Totzonenwerte (voller Tank, nie ein guter Wert).
  {
    Health h;
    h.onResult(Result::TooClose, 100);
    PRUEFE(h.state(100) == State::Implausible, "nur Totzonenwerte seit dem Start: unplausibel, nicht Waiting");
  }
  // Nur Stoerpakete (falsche Summe) sind KEIN Lebenszeichen.
  {
    Health h;
    for (uint32_t t2 = 100; t2 <= 20000; t2 += 100) h.onResult(Result::Checksum, t2);
    PRUEFE(h.state(20000) == State::Waiting && h.lastBad() == Result::Checksum, "nur Stoerpakete seit dem Start: kein Lebenszeichen");
    Health g;
    g.onResult(Result::Ok, 0);
    for (uint32_t t2 = 100; t2 <= 20000; t2 += 100) g.onResult(Result::Checksum, t2);
    PRUEFE(g.state(20000) == State::Offline && g.lastBad() == Result::Checksum, "danach nur Stoerpakete: Offline mit Grund Pruefsumme");
  }
  // Einzelne schlechte Pakete zwischendurch aendern nichts.
  {
    Health h;
    h.onResult(Result::Ok, 1000);
    h.onResult(Result::TooClose, 1100);
    h.onResult(Result::Checksum, 1200);
    h.onResult(Result::Ok, 1300);
    PRUEFE(h.state(1300) == State::Valid && h.lastBad() == Result::None, "Ausreisser zwischen guten Paketen: bleibt Valid");
  }

  // --- Totzone: Rohentfernung und Anzeige ------------------------------------------
  {
    const uint8_t f[4] = {0xFF, 0x00, 0x12, 0x11};   // 18 mm = 0x0012: 0xFF + 0x12 = 0x111 -> 0x11
    uint16_t roh = 0;
    PRUEFE(classify(f, 30, 3000, roh) == Result::TooClose && roh == 18, "Totzone: 18 mm wird als zu nah erkannt, Rohwert 18 bleibt erhalten");
    const uint8_t g[4] = {0xFF, 0x0B, 0xB9, 0xC3};   // 3001 mm
    PRUEFE(classify(g, 30, 3000, roh) == Result::TooFar && roh == 3001, "zu weit: Rohwert 3001 bleibt erhalten");
  }
  PRUEFE(fillFor(State::Implausible, Result::TooClose) == Fill::FullDeadZone, "nur Totzonenwerte: Tank gilt als voll");
  PRUEFE(fillFor(State::Implausible, Result::TooFar) == Fill::Unknown, "nur Werte ausserhalb (zu weit): kein Fuellstand");
  PRUEFE(fillFor(State::Valid, Result::TooClose) == Fill::Measured, "gueltige Werte vorhanden: wie gemessen");
  PRUEFE(fillFor(State::Offline, Result::TooClose) == Fill::Measured, "offline: Werte bleiben unveraendert (keine Annahme 'voll')");
  PRUEFE(fillFor(State::Waiting, Result::None) == Fill::Measured, "noch nichts empfangen: unveraendert");

  printf(fehler ? "\n%d FEHLER\n" : "\nOK\n", fehler);
  return fehler ? 1 : 0;
}
