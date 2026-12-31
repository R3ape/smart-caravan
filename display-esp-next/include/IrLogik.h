#pragma once
// Reine Rechenregeln der IR-Steuerung (tests/host/test_ir.cpp). Ein Signal ist eine Folge von
// Dauern in Mikrosekunden, abwechselnd Traeger an/aus, beginnend mit "an".
#include <math.h>
#include <stdint.h>

namespace irlogik {

constexpr int kMaxDauern = 1024;     // Klimaanlagen senden den ganzen Zustand: lange Telegramme
constexpr int kMinDauern = 16;       // weniger ist Stoerlicht
constexpr uint32_t kSperreMs = 3UL * 60UL * 1000UL;
constexpr uint32_t kReaktionMs = 4UL * 60UL * 1000UL;

// Zwei Aufnahmen derselben Taste: gleiche Anzahl, jede Dauer innerhalb 25 % (mindestens 150 us).
inline bool gleich(const uint16_t* a, int na, const uint16_t* b, int nb) {
  if (na != nb || na < kMinDauern) return false;
  for (int i = 0; i < na; ++i) {
    const int d = a[i] > b[i] ? a[i] - b[i] : b[i] - a[i];
    int tol = (a[i] > b[i] ? a[i] : b[i]) / 4;
    if (tol < 150) tol = 150;
    if (d > tol) return false;
  }
  return true;
}

inline void mitteln(uint16_t* a, const uint16_t* b, int n) {
  for (int i = 0; i < n; ++i) a[i] = static_cast<uint16_t>((static_cast<uint32_t>(a[i]) + b[i]) / 2);
}

// Restliche Sperrzeit nach "Aus" in ms; 0 = frei.
inline uint32_t sperreRest(bool ausGesendet, uint32_t ausSeitMs) {
  if (!ausGesendet || ausSeitMs >= kSperreMs) return 0;
  return kSperreMs - ausSeitMs;
}

enum class Reaktion : uint8_t { Keine, Wartet, Gestartet, NichtErkannt };

// Nur ein Hinweis aus dem Verbrauch: andere Verbraucher koennen ihn verfaelschen.
struct Beobachtung {
  bool aktiv = false;
  uint32_t seit = 0;
  float basisW = NAN;
  Reaktion stand = Reaktion::Keine;

  void start(uint32_t now, float leistungW) {
    aktiv = isfinite(leistungW);
    seit = now; basisW = leistungW;
    stand = aktiv ? Reaktion::Wartet : Reaktion::Keine;
  }
  void abbrechen() { aktiv = false; stand = Reaktion::Keine; }
  void takt(uint32_t now, float leistungW, float schwelleW) {
    if (!aktiv) return;
    if (isfinite(leistungW) && leistungW - basisW >= schwelleW) { stand = Reaktion::Gestartet; aktiv = false; }
    else if (now - seit >= kReaktionMs) { stand = Reaktion::NichtErkannt; aktiv = false; }
  }
};

}  // namespace irlogik
