// Prueft die Verbrauchsschaetzung der Gas-Restreichweite.
#include <cstdio>
#include <cmath>
#include <cstdint>
#include "GasVerbrauch.h"

using namespace gasverbrauch;

static int fehler = 0;
static void pruefe(bool ok, const char* was) {
  if (!ok) { ++fehler; printf("  FEHLER: %s\n", was); }
}
static void nahe(const char* was, float ist, float soll, float tol) {
  if (!(fabsf(ist - soll) <= tol)) { ++fehler; printf("  FEHLER %s: %.3f, erwartet %.3f (+-%.3f)\n", was, ist, soll, tol); }
}

constexpr uint32_t kMin = 60UL * 1000UL;
constexpr uint32_t kStd = 60UL * kMin;

// Fuellt `stunden` Stunden mit linearem Verbrauch (kg je Tag), ein Wert alle 10 min.
// Rueckgabe: letzter kg-Wert; jetzt = Endzeit.
static float fahre(Schaetzer& s, uint32_t start, float kg0, float kgTag, float stunden, uint32_t& jetzt) {
  const int schritte = static_cast<int>(stunden * 6.0F);
  float kg = kg0;
  jetzt = start;
  for (int i = 0; i <= schritte; ++i) {
    jetzt = start + static_cast<uint32_t>(i) * 10 * kMin;
    kg = kg0 - kgTag * (i / 144.0F);   // 144 Schritte = 24 h
    s.beobachte(jetzt, kg);
  }
  return kg;
}

int main() {
  uint32_t jetzt;

  // 1. Ohne Verlauf: Annahme 0,4 kg/Tag
  { Schaetzer s; const Ergebnis e = s.schaetzen(1000, 10.0F, 0.0F);
    nahe("ohne Daten: Annahme", e.kgProTag, 0.4F, 1e-4F);
    pruefe(e.basis == Basis::Annahme, "ohne Daten: Basis Annahme"); }

  // 2. Mit Langzeitmittel, ohne Fenster
  { Schaetzer s; const Ergebnis e = s.schaetzen(1000, 10.0F, 0.6F);
    nahe("Langzeit", e.kgProTag, 0.6F, 1e-4F);
    pruefe(e.basis == Basis::Langzeit, "Basis Langzeit"); }

  // 3. Voller Tag mit 0,5 kg/Tag: Fenster trifft den Verbrauch
  { Schaetzer s; const float kg = fahre(s, 5000, 10.0F, 0.5F, 24.0F, jetzt);
    const Ergebnis e = s.schaetzen(jetzt, kg, 0.0F);
    nahe("24 h, 0,5 kg/Tag", e.kgProTag, 0.5F, 0.03F);
    pruefe(e.basis == Basis::Letzte24h, "Basis Letzte24h");
    nahe("Spanne", e.spanneH, 24.0F, 0.2F);
    const float tage = kg / e.kgProTag;
    nahe("Reichweite 9,5 kg / 0,5", tage, 19.0F, 1.2F); }

  // 4. Schneller Verbrauch (Heizen, 1,2 kg/Tag): Reichweite sinkt entsprechend
  { Schaetzer s; const float kg = fahre(s, 0, 10.0F, 1.2F, 24.0F, jetzt);
    const Ergebnis e = s.schaetzen(jetzt, kg, 0.4F);
    nahe("24 h, 1,2 kg/Tag", e.kgProTag, 1.2F, 0.05F);
    pruefe(kg / e.kgProTag < 9.0F && kg / e.kgProTag > 6.5F, "Reichweite bei 1,2 kg/Tag ca. 7-8 Tage"); }

  // 5. Unter 6 h zaehlt das Fenster noch nicht (Messrauschen)
  { Schaetzer s; const float kg = fahre(s, 0, 10.0F, 2.0F, 5.0F, jetzt);
    const Ergebnis e = s.schaetzen(jetzt, kg, 0.0F);
    nahe("5 h: noch Annahme", e.kgProTag, 0.4F, 1e-4F);
    pruefe(e.basis == Basis::Annahme, "5 h: Basis Annahme"); }

  // 6. Zwischen 6 und 24 h wird gemischt: 12 h bei 0,5 kg/Tag, Basis 0,4 -> w = 1/3
  { Schaetzer s; const float kg = fahre(s, 0, 10.0F, 0.5F, 12.0F, jetzt);
    const Ergebnis e = s.schaetzen(jetzt, kg, 0.0F);
    nahe("12 h gemischt", e.kgProTag, (1.0F/3.0F) * 0.5F + (2.0F/3.0F) * 0.4F, 0.02F);
    pruefe(e.basis == Basis::WirdGelernt, "12 h: Basis WirdGelernt"); }

  // 7. Kein Verbrauch ueber 24 h: Untergrenze statt unendlicher Reichweite
  { Schaetzer s; const float kg = fahre(s, 0, 10.0F, 0.0F, 24.0F, jetzt);
    const Ergebnis e = s.schaetzen(jetzt, kg, 0.4F);
    nahe("kein Verbrauch -> Untergrenze", e.kgProTag, kUntergrenzeKgTag, 1e-4F);
    pruefe(kg / e.kgProTag > 99.0F, "Reichweite ueber 99 Tage"); }

  // 8. Nachfuellen / Flaschentausch beginnt das Fenster neu
  { Schaetzer s; float kg = fahre(s, 0, 4.0F, 1.0F, 24.0F, jetzt);
    s.beobachte(jetzt + 10 * kMin, kg + 6.0F);   // neue Flasche
    pruefe(s.anzahl() == 1, "nach Tausch: nur ein Stuetzpunkt");
    const Ergebnis e = s.schaetzen(jetzt + 10 * kMin, kg + 6.0F, 0.0F);
    pruefe(e.basis == Basis::Annahme, "nach Tausch: wieder Annahme"); }

  // 9. Kleine Schwankung nach oben (Messrauschen) ist KEIN Nachfuellen
  { Schaetzer s; s.beobachte(0, 10.0F); s.beobachte(10 * kMin, 10.3F);
    pruefe(s.anzahl() == 2, "0,3 kg Schwankung bleibt im Fenster"); }

  // 10. Aelter als 24 h faellt heraus, Speicher laeuft nicht ueber
  { Schaetzer s; const float kg = fahre(s, 0, 20.0F, 0.5F, 72.0F, jetzt);
    pruefe(s.anzahl() <= kMax, "Speichergrenze eingehalten");
    const Ergebnis e = s.schaetzen(jetzt, kg, 0.0F);
    pruefe(e.spanneH <= 24.1F, "Spanne hoechstens 24 h");
    nahe("nach 72 h weiter 0,5 kg/Tag", e.kgProTag, 0.5F, 0.03F); }

  // 11. Ungueltige Werte werden ignoriert
  { Schaetzer s; s.beobachte(0, NAN); s.beobachte(0, -1.0F); s.beobachte(0, INFINITY);
    pruefe(s.anzahl() == 0, "NaN/negativ/unendlich ignoriert"); }

  // 12. Zaehlerueberlauf von millis() (alle 49 Tage) stoert nicht
  { Schaetzer s; const uint32_t start = 0xFFFFFFFFu - 12UL * kStd;
    const float kg = fahre(s, start, 10.0F, 0.5F, 24.0F, jetzt);
    pruefe(jetzt < start, "Zaehler ist ueberlaufen (Testaufbau)");
    const Ergebnis e = s.schaetzen(jetzt, kg, 0.0F);
    nahe("ueber den Ueberlauf", e.kgProTag, 0.5F, 0.03F); }

  // 13. Langzeitwert: erst nach 23 h, dann hoechstens einmal je 24 h
  { Schaetzer kurz; float tag = 0;
    const float kg12 = fahre(kurz, 0, 10.0F, 0.5F, 12.0F, jetzt);
    pruefe(!kurz.lerne(jetzt, kg12, tag), "nach 12 h noch kein Tageswert");
    Schaetzer s;
    const float kg = fahre(s, 0, 10.0F, 0.5F, 24.0F, jetzt);
    pruefe(s.lerne(jetzt, kg, tag), "nach 24 h ein Tageswert");
    nahe("Tageswert", tag, 0.5F, 0.03F);
    pruefe(!s.lerne(jetzt + kStd, kg, tag), "gleich danach kein zweiter"); }

  // 14. Der Langzeitwert wirkt als Basis, solange das Fenster noch jung ist
  { Schaetzer s; const float kg = fahre(s, 0, 10.0F, 0.0F, 3.0F, jetzt);
    const Ergebnis e = s.schaetzen(jetzt, kg, 0.7F);
    nahe("junges Fenster -> Langzeit", e.kgProTag, 0.7F, 1e-4F); }

  printf("test_gasverbrauch: %s\n", fehler ? "FEHLER" : "alles in Ordnung");
  return fehler ? 1 : 0;
}
