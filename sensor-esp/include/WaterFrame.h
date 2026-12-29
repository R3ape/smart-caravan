#pragma once
// Messpakete des Ultraschallmoduls A02YYUW (Wassertank), ohne Hardware pruefbar.
//
// Ein Paket sind vier Byte: 0xFF, Hoch, Tief, Summe. Die Entfernung in Millimetern
// steht in Hoch/Tief, die Summe ist (0xFF + Hoch + Tief) auf ein Byte gekuerzt.
//
// Das Modul misst auf rund +-1 cm genau und schwankt knapp ueber seiner Totzone
// (unter ca. 30 mm) staerker. Steht der Wasserspiegel dort, landen einzelne Pakete
// unter der Grenze; bei ganz vollem Tank kann es sogar NUR solche liefern. Fruehere
// Fassung: jedes solche Paket schaltete das Tankmodul sofort auf offline.
//
// Jetzt unterscheidet die Auswertung drei Dinge:
//  - Gueltiger Wert:  Paket mit richtiger Summe und Abstand im Messbereich.
//  - Unplausibel:     Paket mit richtiger Summe, aber Abstand ausserhalb des Messbereichs.
//                     Der Sensor lebt (er antwortet), der Wert taugt nur nicht.
//  - Offline:         laenger als kGraceMs kein Paket mit richtiger Summe mehr, also der
//                     Sensor antwortet wirklich nicht (Kabel ab, Modul tot).
// Einzelne schlechte Pakete werden verworfen und aendern nichts am Zustand.
#include <stdint.h>

namespace waterframe {

enum class Result : uint8_t {
  None,       // noch kein vollstaendiges Paket
  Ok,         // gueltige Entfernung
  Checksum,   // Summe stimmt nicht (Stoerung auf der Leitung)
  TooClose,   // unter der Untergrenze (Totzone des Moduls)
  TooFar,     // ueber der Obergrenze
};

// Wie lange ohne gueltiges Paket, bis das Modul als offline gilt.
constexpr uint32_t kGraceMs = 5000;
inline bool timedOut(uint32_t ageMs) { return ageMs > kGraceMs; }

inline Result classify(const uint8_t f[4], uint16_t minMm, uint16_t maxMm, uint16_t& mm) {
  if (static_cast<uint8_t>(f[0] + f[1] + f[2]) != f[3]) return Result::Checksum;
  const uint16_t d = static_cast<uint16_t>((static_cast<uint16_t>(f[1]) << 8) | f[2]);
  mm = d;   // auch bei TooClose/TooFar gesetzt: die Rohentfernung hilft bei der Fehlersuche
  if (d < minMm) return Result::TooClose;
  if (d > maxMm) return Result::TooFar;
  return Result::Ok;
}

// Gesundheit des Sensors aus dem Strom der Ergebnisse, getrennt von der Hardware (Zeit wird uebergeben).
enum class State : uint8_t {
  Waiting,       // noch nie ein Lebenszeichen
  Valid,         // gueltiger Wert vor hoechstens kGraceMs
  Implausible,   // lebt, liefert aber seit kGraceMs nur Werte ausserhalb des Messbereichs
  Offline,       // seit mehr als kGraceMs kein Paket mit richtiger Summe
};

class Health {
 public:
  void onResult(Result r, uint32_t nowMs) {
    switch (r) {
      case Result::Ok:       lastValid_ = nowMs; hasValid_ = true; lastAlive_ = nowMs; hasAlive_ = true; lastBad_ = Result::None; break;
      case Result::TooClose:
      case Result::TooFar:   lastAlive_ = nowMs; hasAlive_ = true; lastBad_ = r; break;   // Summe stimmt: der Sensor lebt
      case Result::Checksum: lastBad_ = r; break;                                         // Stoerung, KEIN Lebenszeichen
      case Result::None:     break;
    }
  }
  State state(uint32_t nowMs) const {
    if (hasValid_ && nowMs - lastValid_ <= kGraceMs) return State::Valid;
    if (hasAlive_ && nowMs - lastAlive_ <= kGraceMs) return State::Implausible;
    return hasAlive_ ? State::Offline : State::Waiting;
  }
  // Zuletzt verworfenes Paket seit dem letzten guten (None, wenn seitdem keines).
  Result lastBad() const { return lastBad_; }

 private:
  uint32_t lastValid_ = 0, lastAlive_ = 0;
  bool hasValid_ = false, hasAlive_ = false;
  Result lastBad_ = Result::None;
};

// Was die Fuellstandsanzeige aus dem Zustand macht.
enum class Fill : uint8_t {
  Measured,       // Werte wie gemessen (gueltig; bei Offline unveraendert)
  FullDeadZone,   // lebt, liefert aber nur Werte in der Totzone: der Spiegel ist ganz oben, Tank gilt als voll
  Unknown,        // lebt, liefert aber nur Werte ausserhalb des Messbereichs nach oben (kein Echo): kein Fuellstand
};
inline Fill fillFor(State s, Result lastBad) {
  if (s != State::Implausible) return Fill::Measured;
  return lastBad == Result::TooClose ? Fill::FullDeadZone : Fill::Unknown;
}

// Setzt den Byte-Strom zu Paketen zusammen; ein Paket beginnt immer mit 0xFF.
class Stream {
 public:
  Result feed(uint8_t b, uint16_t minMm, uint16_t maxMm, uint16_t& mm) {
    if (pos_ == 0 && b != 0xFF) return Result::None;
    f_[pos_++] = b;
    if (pos_ < 4) return Result::None;
    pos_ = 0;
    return classify(f_, minMm, maxMm, mm);
  }

 private:
  uint8_t f_[4]{};
  uint8_t pos_ = 0;
};

}  // namespace waterframe
