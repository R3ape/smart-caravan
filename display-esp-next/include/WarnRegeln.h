#pragma once
// Wann trifft eine Warnung zu? Reine Funktionen mit Hysterese; Mindestdauern stehen in den
// zurueckgegebenen Eingaengen (Warnungen.h). Getestet in tests/host/test_warnungen.cpp.
#include <math.h>
#include <stdint.h>
#include "Warnungen.h"

namespace warnregel {

using warn::Eingang;
using warn::Stufe;

constexpr uint32_t kSek = 1000;
constexpr uint32_t kMin = 60 * kSek;

inline Eingang eingang(uint32_t hinweisMs, uint32_t warnungMs, uint32_t alarmMs, uint32_t ausMs) {
  Eingang e;
  e.vorhanden = true;
  e.anMs[0] = hinweisMs; e.anMs[1] = warnungMs; e.anMs[2] = alarmMs;
  e.ausMs = ausMs;
  return e;
}

// ---- Frost -----------------------------------------------------------------
struct FrostGrenzen {
  float hinweisAussenC = 3.0F;
  float warnungC = 3.0F;
  float alarmC = 1.0F;
  float hystereseK = 1.0F;
  float mindestFuellProzent = 5.0F;
};

struct FrostWerte {
  bool tankAussen = false;        // Einstellung "Tank liegt": false = innen (Standard)
  float innenC = NAN;             // NAN = keine gueltigen Daten
  float aussenC = NAN;
  float wasserProzent = NAN;      // NAN = unbekannt
};

inline bool wasserUnbekannt(const FrostWerte& w) { return !isfinite(w.wasserProzent); }

// Eine Stufe bleibt, bis die Temperatur um die Hysterese ueber ihrer Schwelle liegt.
inline bool kalt(float c, float grenze, bool warAktiv, float hysterese) {
  return isfinite(c) && c <= grenze + (warAktiv ? hysterese : 0.0F);
}

inline Eingang frost(const FrostWerte& w, const FrostGrenzen& g, Stufe bisher) {
  Eingang e = eingang(10 * kMin, 10 * kMin, 10 * kMin, 2 * kMin);
  if (!wasserUnbekannt(w) && w.wasserProzent <= g.mindestFuellProzent) {
    e.daten = true;               // Tank so gut wie leer: keine Frostwarnung
    return e;
  }
  const float massgeblich = w.tankAussen ? w.aussenC : w.innenC;
  Stufe s = Stufe::Keine;
  if (kalt(massgeblich, g.alarmC, bisher >= Stufe::Alarm, g.hystereseK)) s = Stufe::Alarm;
  else if (kalt(massgeblich, g.warnungC, bisher >= Stufe::Warnung, g.hystereseK)) s = Stufe::Warnung;
  else if (kalt(w.aussenC, g.hinweisAussenC, bisher >= Stufe::Hinweis, g.hystereseK)) s = Stufe::Hinweis;
  e.stufe = s;
  // Ohne die massgebliche Temperatur ist "keine Warnung" kein "alles gut".
  e.daten = s != Stufe::Keine || isfinite(massgeblich);
  return e;
}

// ---- Landstrom-Last --------------------------------------------------------
constexpr int kAbsicherungen[] = {4, 6, 10, 13, 16};
constexpr int kAbsicherungStandard = 6;

inline bool absicherungGueltig(int a) {
  for (int k : kAbsicherungen) if (k == a) return true;
  return false;
}

struct LandstromWerte {
  bool stromBekannt = false;
  float stromA = 0;
  float leistungW = NAN;
  float spannungV = 0;            // 0 = unbekannt
};

// Strom des Shelly, sonst Leistung durch gemessene Spannung, ersatzweise 230 V.
inline float landstromA(const LandstromWerte& w) {
  if (w.stromBekannt && isfinite(w.stromA) && w.stromA >= 0) return w.stromA;
  if (!isfinite(w.leistungW) || w.leistungW < 0) return NAN;
  const float v = (w.spannungV > 150.0F && w.spannungV < 280.0F) ? w.spannungV : 230.0F;
  return w.leistungW / v;
}

inline float freieLeistungW(const LandstromWerte& w, int absicherungA) {
  const float a = landstromA(w);
  if (!isfinite(a)) return NAN;
  const float v = (w.spannungV > 150.0F && w.spannungV < 280.0F) ? w.spannungV : 230.0F;
  const float frei = (absicherungA - a) * v;
  return frei > 0 ? frei : 0;
}

inline Eingang landstrom(float stromA, int absicherungA, Stufe bisher) {
  Eingang e = eingang(0, 30 * kSek, 5 * kSek, 10 * kSek);
  if (!isfinite(stromA) || absicherungA <= 0) return e;
  e.daten = true;
  const float anteil = stromA / static_cast<float>(absicherungA);
  if (anteil >= (bisher >= Stufe::Alarm ? 0.90F : 0.95F)) e.stufe = Stufe::Alarm;
  else if (anteil >= (bisher >= Stufe::Warnung ? 0.75F : 0.80F)) e.stufe = Stufe::Warnung;
  return e;
}

// ---- CO2 -------------------------------------------------------------------
constexpr int kCo2Gelb = 1000;
constexpr int kCo2Rot = 2000;
constexpr int kCo2Hysterese = 100;

// Farbstufe 0 gruen, 1 orange, 2 rot; "bisher" haelt die Stufe bis 100 ppm unter ihrer Schwelle.
inline uint8_t co2Farbe(int ppm, uint8_t bisher) {
  if (ppm >= kCo2Rot || (bisher >= 2 && ppm >= kCo2Rot - kCo2Hysterese)) return 2;
  if (ppm >= kCo2Gelb || (bisher >= 1 && ppm >= kCo2Gelb - kCo2Hysterese)) return 1;
  return 0;
}

inline Eingang co2(bool gueltig, int ppm, Stufe bisher) {
  Eingang e = eingang(5 * kMin, 5 * kMin, 0, 1 * kMin);
  if (!gueltig) return e;
  e.daten = true;
  const uint8_t war = bisher >= Stufe::Warnung ? 2 : bisher >= Stufe::Hinweis ? 1 : 0;
  const uint8_t f = co2Farbe(ppm, war);
  e.stufe = f == 2 ? Stufe::Warnung : f == 1 ? Stufe::Hinweis : Stufe::Keine;
  return e;
}

// ---- Batterie-Reserve ------------------------------------------------------
inline Eingang batterieReserve(float socProzent, float stromA, float reserveProzent, Stufe bisher) {
  Eingang e = eingang(0, 1 * kMin, 0, 1 * kMin);
  if (!isfinite(socProzent)) return e;
  e.daten = true;
  const bool war = bisher >= Stufe::Warnung;
  const bool laedt = isfinite(stromA) && stromA > 0.05F;
  if (!laedt && socProzent <= reserveProzent + (war ? 2.0F : 0.0F)) e.stufe = Stufe::Warnung;
  return e;
}

// ---- Ladesteuerung -----------------------------------------------------------
// "Laedt nicht" meldet erst die Ladesteuerung selbst (nach 5 Minuten). Ist der Plug nicht
// erreichbar, bleibt eine Meldung stehen - ausser es gibt gerade keinen Landstrom.
inline warn::Eingang ladenLaedtNicht(bool eingerichtet, bool plugOnline, bool laedtNicht, bool ohneStrom) {
  warn::Eingang e = eingang(kMin, kMin, kMin, 5 * kMin);
  e.vorhanden = eingerichtet;
  e.daten = plugOnline || ohneStrom;
  if (plugOnline && laedtNicht) e.stufe = warn::Stufe::Warnung;
  return e;
}

// Plug seit 5 Minuten weg, obwohl die Automatik ihn braucht. Ohne Landstrom ist das normal.
inline warn::Eingang ladeplugOffline(bool automatikAktiv, bool plugOnline, bool ohneStrom) {
  warn::Eingang e = eingang(5 * kMin, 5 * kMin, 5 * kMin, 30 * kSek);
  e.vorhanden = automatikAktiv;
  e.daten = true;
  if (!plugOnline && !ohneStrom) e.stufe = warn::Stufe::Hinweis;
  return e;
}

}  // namespace warnregel
