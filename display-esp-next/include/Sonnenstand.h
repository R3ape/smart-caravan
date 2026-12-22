#pragma once
// Sonnenauf- und -untergang aus Datum und Ort, ohne Internet und ohne Hardware.
//
// Rechenweg: vereinfachte NOAA-Formeln (Deklination und Zeitgleichung aus dem
// Tag des Jahres, Stundenwinkel fuer den Sonnenmittelpunkt 0,833 Grad unter
// dem Horizont). Die Abweichung gegen amtliche Tafeln liegt bei ein bis zwei
// Minuten, fuer das Abdunkeln eines Displays mehr als genug.
//
// Zeitbezug: ergebnisse in lokalen Minuten seit Mitternacht. Der Zeitversatz
// zu UTC wird vom Aufrufer uebergeben (im Display aus der eingestellten
// Zeitzone abgeleitet), damit diese Datei ohne Zeitzonen-Datenbank auskommt.

#include <cmath>

namespace sonnenstand {

enum class Art : unsigned char {
  Normal,        // Sonne geht auf und unter
  Polartag,      // Sonne geht nicht unter
  Polarnacht,    // Sonne geht nicht auf
};

struct Zeiten {
  Art art = Art::Normal;
  int aufgangMin = 0;     // lokale Minuten seit Mitternacht, 0..1439
  int untergangMin = 0;
};

// Ortsvorgaben statt Koordinaten: die Zeitzone allein legt nur die Laenge grob
// fest, die Breite (und damit die Tageslaenge) kaeme nicht heraus. Jeder Eintrag
// steht fuer eine Gegend; die Abweichung innerhalb davon liegt bei einigen Minuten.
// Nur Gegenden in der Zeitzone Mitteleuropa, weil das Display seine Uhr danach stellt.
struct Ort {
  const char* name;
  double breite;   // Nord positiv
  double laenge;   // Ost positiv
};
inline constexpr Ort kOrte[] = {
  {"Norddeutschland", 53.5, 10.0},
  {"Mitteldeutschland", 51.0, 10.0},
  {"Süddeutschland", 48.2, 11.5},
  {"Österreich", 47.5, 14.0},
  {"Schweiz", 46.8, 8.2},
  {"Niederlande / Belgien", 51.5, 5.0},
  {"Dänemark", 56.0, 10.0},
  {"Südschweden", 58.0, 14.0},
  {"Südnorwegen", 59.9, 10.0},
  {"Nordfrankreich", 48.9, 2.3},
  {"Südfrankreich", 43.6, 3.9},
  {"Nordspanien", 42.5, -3.5},
  {"Südspanien", 37.4, -4.5},
  {"Norditalien", 45.4, 10.0},
  {"Süditalien", 40.8, 14.5},
  {"Kroatien", 44.5, 15.5},
  {"Slowenien", 46.1, 14.8},
  {"Tschechien", 49.8, 15.5},
  {"Polen", 52.0, 19.0},
  {"Ungarn", 47.2, 19.5},
};
inline constexpr int kOrtAnzahl = static_cast<int>(sizeof(kOrte) / sizeof(kOrte[0]));
inline const Ort& ort(int index) {
  return kOrte[(index >= 0 && index < kOrtAnzahl) ? index : 1];   // Vorgabe: Mitteldeutschland
}

namespace intern {
constexpr double kPi = 3.14159265358979323846;
inline double rad(double grad) { return grad * kPi / 180.0; }
inline double deg(double r) { return r * 180.0 / kPi; }
inline int lokal(double utcMin, int versatzMin) {
  int m = static_cast<int>(std::lround(utcMin)) + versatzMin;
  m %= 1440;
  if (m < 0) m += 1440;
  return m;
}
}  // namespace intern

// tagImJahr: 1 = 1. Januar. Breite: Nord positiv. Laenge: Ost positiv.
inline Zeiten berechne(int tagImJahr, double breiteGrad, double laengeGrad, int utcVersatzMin) {
  using namespace intern;
  Zeiten z;
  const double g = 2.0 * kPi / 365.0 * (tagImJahr - 1);
  const double zeitgleichung = 229.18 * (0.000075 + 0.001868 * std::cos(g) - 0.032077 * std::sin(g)
                                         - 0.014615 * std::cos(2 * g) - 0.040849 * std::sin(2 * g));
  const double dekl = 0.006918 - 0.399912 * std::cos(g) + 0.070257 * std::sin(g)
                      - 0.006758 * std::cos(2 * g) + 0.000907 * std::sin(2 * g)
                      - 0.002697 * std::cos(3 * g) + 0.00148 * std::sin(3 * g);
  const double b = rad(breiteGrad);
  const double nenner = std::cos(b) * std::cos(dekl);
  if (nenner < 1e-9) {                     // exakt am Pol: Vorzeichen der Deklination entscheidet
    z.art = (breiteGrad * dekl > 0) ? Art::Polartag : Art::Polarnacht;
    return z;
  }
  const double c = std::cos(rad(90.833)) / nenner - std::tan(b) * std::tan(dekl);
  if (c > 1.0) { z.art = Art::Polarnacht; return z; }
  if (c < -1.0) { z.art = Art::Polartag; return z; }
  const double ha = deg(std::acos(c));     // Stundenwinkel in Grad
  z.aufgangMin = lokal(720.0 - 4.0 * (laengeGrad + ha) - zeitgleichung, utcVersatzMin);
  z.untergangMin = lokal(720.0 - 4.0 * (laengeGrad - ha) - zeitgleichung, utcVersatzMin);
  return z;
}

// Ist es zur lokalen Minute "jetzt" dunkel genug zum Abdunkeln?
// vorlaufMin schiebt beide Grenzen nach aussen: Abdunkeln beginnt erst
// vorlaufMin nach Sonnenuntergang (Daemmerung) und endet vorlaufMin vor dem
// Sonnenaufgang.
inline bool istNacht(const Zeiten& z, int jetztMin, int vorlaufMin) {
  if (z.art == Art::Polarnacht) return true;
  if (z.art == Art::Polartag) return false;
  int von = (z.untergangMin + vorlaufMin) % 1440;
  int bis = ((z.aufgangMin - vorlaufMin) % 1440 + 1440) % 1440;
  if (von == bis) return false;
  return von < bis ? (jetztMin >= von && jetztMin < bis)
                   : (jetztMin >= von || jetztMin < bis);
}

}  // namespace sonnenstand
