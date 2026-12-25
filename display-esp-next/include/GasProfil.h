#pragma once
#include <math.h>
#include <stdint.h>

// Gas-Flaschenprofile: je Flaschengroesse (5 und 11 kg Propan) merkt sich das
// Display die Hoehen "leer" und "voll" des Mopeka. Wer die Flasche wechselt,
// verliert damit die eingelernten Werte der anderen nicht.
//
// BEWUSST ohne Arduino-Abhaengigkeit, damit sie am Rechner nachgerechnet werden
// kann (tests/host/test_gasprofil.cpp).
//
// Startwerte, solange noch nichts eingelernt wurde - GROB GERECHNET, nicht
// gemessen: Fuellhoehe = Fluessiggas-Volumen / Innenquerschnitt + Versatz.
//   * Propan fluessig rund 0,5 kg je Liter (bei 15 Grad C),
//   * Aussendurchmesser 5 kg: 230 mm, 11 kg: 300 mm, Wandstaerke rund 3 mm,
//   * Versatz 22 mm fuer den gewoelbten Boden und die Sensorauflage. Der Versatz
//     ist aus EINER Messung zurueckgerechnet: 11 kg voll = 346 mm am Mopeka.
// Der 11-kg-Wert stimmt damit an dieser einen Flasche; der 5-kg-Wert ist reine
// Rechnung (Durchmesser angenommen) und sollte mit "Jetzt als VOLL" nachgestellt
// werden. "Leer" ist der Versatz plus ein paar Millimeter Restgas.
namespace gasprofil {

constexpr int kGroessen = 2;
constexpr int kKg[kGroessen] = {5, 11};

constexpr float kDichteKgJeL = 0.5F;
constexpr float kWandMm = 3.0F;
constexpr float kVersatzMm = 22.0F;
constexpr float kRestMm = 3.0F;
constexpr float kPi = 3.14159265F;

// -1 = keine bekannte Groesse. Toleranz, weil das Feld eine Fliesskommazahl ist.
inline int groessenIndex(float kg) {
  for (int i = 0; i < kGroessen; ++i)
    if (fabsf(kg - static_cast<float>(kKg[i])) < 0.05F) return i;
  return -1;
}

inline float aussenDurchmesserMm(int kg) { return kg <= 5 ? 230.0F : 300.0F; }

struct Hoehen {
  float leerMm = 0.0F;
  float vollMm = 0.0F;
};

inline Hoehen startwerte(int kg) {
  const float dInnen = aussenDurchmesserMm(kg) - 2.0F * kWandMm;
  const float flaecheMm2 = kPi * (dInnen * 0.5F) * (dInnen * 0.5F);
  const float literVoll = static_cast<float>(kg) / kDichteKgJeL;
  Hoehen h;
  h.leerMm = roundf(kVersatzMm + kRestMm);
  h.vollMm = roundf(literVoll * 1.0e6F / flaecheMm2 + kVersatzMm);
  return h;
}

// Ein Paar ist brauchbar, wenn voll deutlich ueber leer liegt.
inline bool brauchbar(float leerMm, float vollMm) {
  return isfinite(leerMm) && isfinite(vollMm) && leerMm >= 0.0F && vollMm > leerMm + 1.0F && vollMm <= 2000.0F;
}

}  // namespace gasprofil
