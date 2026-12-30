#pragma once
// Verbrauchszaehler fuer den Urlaubsmodus: Wasser (Liter) und Gas (kg) seit Reisebeginn.
//
// Gemessen wird ein FUELLSTAND, kein Verbrauch. Der Verbrauch ist die Summe der Abnahmen.
// Drei Dinge duerfen ihn nicht verfaelschen:
//  - Schwappen und Messrauschen: erst ein Median ueber ein Zeitfenster, dann eine Schwelle
//    (Hysterese) - Schwankungen unterhalb der Schwelle zaehlen weder in die eine noch in die
//    andere Richtung.
//  - Nachfuellen und Flaschenwechsel: ein Anstieg ueber die Schwelle setzt nur die Bezugshoehe
//    neu und zaehlt nichts.
//  - Entleeren: eine Abnahme ueber der oberen Grenze in einem Fenster gilt als Ablassen, nicht
//    als Verbrauch (Tank im Herbst leeren). Die Bezugshoehe folgt trotzdem.

#include <algorithm>
#include <cmath>

namespace verbrauch {

constexpr int kMaxProben = 64;

// Sammelt Messwerte eines Zeitfensters und liefert deren Median.
class Fenster {
 public:
  void add(float v) { if (std::isfinite(v) && n_ < kMaxProben) p_[n_++] = v; }
  int anzahl() const { return n_; }
  void leeren() { n_ = 0; }
  bool median(float& out) const {
    if (n_ <= 0) return false;
    float c[kMaxProben];
    for (int i = 0; i < n_; ++i) c[i] = p_[i];
    std::sort(c, c + n_);
    out = (n_ % 2) ? c[n_ / 2] : 0.5F * (c[n_ / 2 - 1] + c[n_ / 2]);
    return true;
  }
 private:
  float p_[kMaxProben];
  int n_ = 0;
};

// Summiert die Abnahmen eines Fuellstands.
class Zaehler {
 public:
  void neuBeginnen() { summe_ = 0; basis_ = NAN; }
  void laden(float summe, float basis) { summe_ = std::isfinite(summe) && summe > 0 ? summe : 0; basis_ = basis; }
  float summe() const { return summe_; }
  float basis() const { return basis_; }
  bool bekannt() const { return std::isfinite(basis_); }
  // v: Fensterwert (Median). schritt: Schwelle. grenze: groesste Abnahme, die noch Verbrauch ist.
  // Liefert true, wenn sich Summe oder Bezug geaendert haben (dann speichern).
  bool neuerWert(float v, float schritt, float grenze) {
    if (!std::isfinite(v)) return false;
    if (!std::isfinite(basis_)) { basis_ = v; return true; }
    const float d = basis_ - v;
    if (d >= schritt) {
      if (d <= grenze) summe_ += d;
      basis_ = v;
      return true;
    }
    if (d <= -schritt) { basis_ = v; return true; }
    return false;
  }
 private:
  float summe_ = 0;
  float basis_ = NAN;
};

// Schwellen: Frischwasser (Liter) und Gas (kg).
constexpr float kWasserSchritt = 1.0F, kWasserGrenze = 40.0F;
constexpr float kGasSchritt = 0.1F, kGasGrenze = 3.0F;

}  // namespace verbrauch
