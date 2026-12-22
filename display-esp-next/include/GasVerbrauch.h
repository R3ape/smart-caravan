#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

// Gasverbrauch und Restreichweite aus dem tatsaechlichen Fuellstandsverlauf.
// Reine Logik ohne Arduino/LVGL-Abhaengigkeit (Hosttest: tests/host/test_gasverbrauch.cpp).
//
// Grundgedanke: Verbrauch = Rueckgang der Restmenge je Zeit. Gemessen wird ueber ein
// gleitendes Fenster der letzten 24 Stunden; die Zeitbasis ist millis(), die Uhr
// (NTP/Handy) wird NICHT gebraucht. Gas wird stossweise verbraucht (Kochen, Heizen),
// deshalb zaehlt das Fenster erst nach und nach:
//   unter 6 h   -> noch zu wenig Rueckgang, um ihn vom Messrauschen zu trennen:
//                  es gilt der Langzeitmittel (oder die Annahme 0,4 kg/Tag)
//   6 bis 24 h  -> Fenster und Basis werden gemischt, das Fenster zaehlt immer mehr
//   ab 24 h     -> nur noch das Fenster
// Aus jeder vollen 24-h-Spanne wird einmal ein Tageswert in den Langzeitmittel
// uebernommen (der ueberlebt Neustarts). Nachfuellen oder Flaschentausch (Stand steigt
// um mehr als 0,5 kg) beginnt das Fenster neu.
namespace gasverbrauch {

constexpr uint32_t kAbstandMs = 10UL * 60UL * 1000UL;        // ein Stuetzpunkt je 10 min
constexpr uint32_t kFensterMs = 24UL * 3600UL * 1000UL;
constexpr float kNachfuellKg = 0.5F;
constexpr float kMindestH = 6.0F;
constexpr float kVollH = 24.0F;
constexpr float kLernH = 23.0F;                              // ab hier zaehlt das Fenster als "voller Tag"
constexpr float kAnnahmeKgTag = 0.4F;
constexpr float kUntergrenzeKgTag = 0.05F;                   // sonst waere die Reichweite unendlich
constexpr int kMax = 150;                                    // 24 h / 10 min = 144, mit Reserve

enum class Basis : uint8_t { Annahme, Langzeit, WirdGelernt, Letzte24h };

struct Ergebnis {
  float kgProTag;
  Basis basis;
  float spanneH;   // wie lange das Fenster schon misst
};

class Schaetzer {
 public:
  // Bei jedem neuen, GUELTIGEN Messwert aufrufen. Legt hoechstens alle 10 min einen
  // Stuetzpunkt an und verwirft alles, was aelter als 24 h ist.
  void beobachte(uint32_t jetztMs, float kg) {
    if (!isfinite(kg) || kg < 0.0F) return;
    if (n_ > 0 && kg > s_[n_ - 1].kg + kNachfuellKg) { n_ = 0; gelerntGesetzt_ = false; }   // nachgefuellt
    if (n_ > 0 && static_cast<uint32_t>(jetztMs - s_[n_ - 1].ms) < kAbstandMs) return;
    int alt = 0;
    while (alt < n_ && static_cast<uint32_t>(jetztMs - s_[alt].ms) > kFensterMs) ++alt;
    if (n_ - alt >= kMax) alt = n_ - kMax + 1;
    if (alt > 0) { memmove(s_, s_ + alt, sizeof(Punkt) * (n_ - alt)); n_ -= alt; }
    s_[n_].ms = jetztMs; s_[n_].kg = kg; ++n_;
  }

  Ergebnis schaetzen(uint32_t jetztMs, float kg, float langzeitKgTag) const {
    const bool hatLang = isfinite(langzeitKgTag) && langzeitKgTag >= kUntergrenzeKgTag;
    const float basis = hatLang ? langzeitKgTag : kAnnahmeKgTag;
    Ergebnis e{basis, hatLang ? Basis::Langzeit : Basis::Annahme, 0.0F};
    float spanne = 0.0F;
    const float fenster = fensterRate(jetztMs, kg, spanne);
    e.spanneH = spanne;
    if (!isfinite(fenster) || spanne < kMindestH) return begrenzt(e);
    float w = (spanne - kMindestH) / (kVollH - kMindestH);
    if (w > 1.0F) w = 1.0F;
    e.kgProTag = w * fenster + (1.0F - w) * basis;
    e.basis = spanne >= kLernH ? Basis::Letzte24h : Basis::WirdGelernt;
    return begrenzt(e);
  }

  // true, wenn eine volle 24-h-Spanne vorliegt UND seit dem letzten Mal 24 h vergangen
  // sind; dann ist `kgProTag` der Tageswert fuer den Langzeitmittel.
  bool lerne(uint32_t jetztMs, float kg, float& kgProTag) {
    float spanne = 0.0F;
    const float fenster = fensterRate(jetztMs, kg, spanne);
    if (!isfinite(fenster) || spanne < kLernH) return false;
    if (gelerntGesetzt_ && static_cast<uint32_t>(jetztMs - gelerntMs_) < kFensterMs) return false;
    gelerntGesetzt_ = true; gelerntMs_ = jetztMs;
    kgProTag = fenster;
    return true;
  }

  int anzahl() const { return n_; }
  void leeren() { n_ = 0; gelerntGesetzt_ = false; }

 private:
  struct Punkt { uint32_t ms; float kg; };
  Punkt s_[kMax];
  int n_ = 0;
  bool gelerntGesetzt_ = false;
  uint32_t gelerntMs_ = 0;

  static Ergebnis begrenzt(Ergebnis e) {
    if (!(e.kgProTag >= kUntergrenzeKgTag)) e.kgProTag = kUntergrenzeKgTag;
    return e;
  }

  // Rueckgang je Tag ueber das Fenster. Der Anfang wird aus bis zu drei Stuetzpunkten
  // gemittelt, das mindert das Messrauschen (Mopeka: wenige Prozent).
  float fensterRate(uint32_t jetztMs, float kg, float& spanneH) const {
    spanneH = 0.0F;
    if (n_ < 2 || !isfinite(kg)) return NAN;
    spanneH = static_cast<float>(static_cast<uint32_t>(jetztMs - s_[0].ms)) / 3600000.0F;
    if (spanneH <= 0.0F) return NAN;
    const int m = n_ < 3 ? n_ : 3;
    float summe = 0.0F;
    for (int i = 0; i < m; ++i) summe += s_[i].kg;
    float rueckgang = summe / m - kg;
    if (rueckgang < 0.0F) rueckgang = 0.0F;
    return rueckgang / (spanneH / 24.0F);
  }
};

}  // namespace gasverbrauch
