// Prueft Druck auf Meereshoehe und die Wettertendenz aus dem Druckverlauf.
#include <cstdio>
#include <cmath>
#include "Wetter.h"

static int fehler = 0;
static void pruefe(bool ok, const char* was) { if (!ok) { ++fehler; printf("  FEHLER: %s\n", was); } }
static void nahe(const char* was, float ist, float soll, float tol) {
  if (!(std::fabs(ist - soll) <= tol)) { ++fehler; printf("  FEHLER %s: %.3f, erwartet %.3f\n", was, ist, soll); }
}

// Fuettert einen Verlauf: Start 1000 hPa, danach lineare Aenderung je Stunde.
static wetter::Ergebnis lauf(float hPaProStunde, int stunden, float rauschen = 0.0F) {
  wetter::Druckverlauf v;
  int32_t t = 0;
  for (int i = 0; i <= stunden * 6; ++i, t += 600) {
    const float zufall = rauschen * (((i * 37) % 11) - 5) / 5.0F;
    v.add(t, 1000.0F + hPaProStunde * (t / 3600.0F) + zufall);
  }
  return v.bewerte(t - 600);
}

int main() {
  using namespace wetter;
  // --- Meereshoehe ---
  nahe("Hoehe 0 aendert nichts", meereshoehe(1013.0F, 0), 1013.0F, 0.01F);
  nahe("Hoehe 100 m", meereshoehe(1001.0F, 100), 1013.0F, 0.8F);     // ca. 12 hPa je 100 m
  nahe("Hoehe 500 m", meereshoehe(955.0F, 500), 1013.0F, 1.5F);
  pruefe(meereshoehe(1000.0F, 1000) > meereshoehe(1000.0F, 100), "mehr Hoehe, mehr Reduktion");
  nahe("Unter dem Meer", meereshoehe(1020.0F, -100), 1008.0F, 1.5F);
  pruefe(!std::isfinite(meereshoehe(NAN, 100)), "ohne Druck kein Wert");
  pruefe(!std::isfinite(meereshoehe(1000.0F, kHoeheUnbekannt)), "ohne Hoehe kein Wert");

  // --- Tendenz ---
  Ergebnis e = lauf(0.0F, 3);
  pruefe(e.tendenz == Tendenz::Gleich, "konstant: gleich");
  nahe("konstant dp3", e.dp3, 0.0F, 0.01F);
  e = lauf(-1.0F, 3);                                   // -3 hPa in 3 h
  pruefe(e.tendenz == Tendenz::Schlechter, "faellt 3 hPa/3h: schlechter");
  nahe("dp3 -3", e.dp3, -3.0F, 0.05F);
  e = lauf(-2.0F, 3);                                   // -6 hPa in 3 h
  pruefe(e.tendenz == Tendenz::SchnellSchlechter, "faellt 6 hPa/3h: schnell schlechter");
  e = lauf(1.0F, 3);
  pruefe(e.tendenz == Tendenz::Besser, "steigt 3 hPa/3h: besser");
  e = lauf(0.3F, 3);                                    // 0,9 hPa/3h: unter der Grenze
  pruefe(e.tendenz == Tendenz::Gleich, "0,9 hPa/3h: noch gleich");
  e = lauf(-0.45F, 3);                                  // -1,35 hPa/3h
  pruefe(e.tendenz == Tendenz::Gleich, "-1,35 hPa/3h: noch gleich");
  e = lauf(-0.55F, 3);                                  // -1,65 hPa/3h
  pruefe(e.tendenz == Tendenz::Schlechter, "-1,65 hPa/3h: schlechter");

  // Rauschen von +-0,3 hPa aendert die Aussage nicht
  e = lauf(-1.0F, 3, 0.3F);
  pruefe(e.tendenz == Tendenz::Schlechter, "mit Rauschen: schlechter");
  nahe("mit Rauschen dp3", e.dp3, -3.0F, 0.4F);
  e = lauf(0.0F, 3, 0.3F);
  pruefe(e.tendenz == Tendenz::Gleich, "Rauschen allein: gleich");

  // Zu wenig Daten: nach 30 Minuten keine Aussage, nach einer Stunde schon
  e = lauf(-1.0F, 0);
  pruefe(e.tendenz == Tendenz::Unbekannt, "ein Wert: unbekannt");
  { Druckverlauf v; for (int i = 0; i < 4; ++i) v.add(i * 600, 1000.0F - i); 
    pruefe(v.bewerte(1800).tendenz == Tendenz::Unbekannt, "30 Minuten: unbekannt"); }
  { Druckverlauf v; for (int i = 0; i <= 6; ++i) v.add(i * 600, 1000.0F - i * 0.5F);
    pruefe(v.bewerte(3600).tendenz != Tendenz::Unbekannt, "eine Stunde: Aussage"); }

  // Ein Wert je 10 Minuten: dichtere Werte werden verworfen
  { Druckverlauf v; pruefe(v.add(0, 1000.0F), "erster Wert"); pruefe(!v.add(300, 1000.0F), "zu dicht verworfen");
    pruefe(v.add(600, 1000.0F), "nach 10 min angenommen"); pruefe(v.anzahl() == 2, "zwei Werte"); }
  // Unsinn wird nicht gespeichert
  { Druckverlauf v; pruefe(!v.add(0, NAN), "NaN"); pruefe(!v.add(0, 0.0F), "0 hPa"); pruefe(!v.add(0, 5000.0F), "5000 hPa"); }
  // Sprung (Fahrt ueber einen Pass) verwirft den alten Verlauf
  { Druckverlauf v; for (int i = 0; i < 12; ++i) v.add(i * 600, 1000.0F);
    pruefe(v.anzahl() == 12, "zwoelf Werte");
    v.add(12 * 600, 985.0F);
    pruefe(v.anzahl() == 1, "Sprung: Verlauf neu"); }
  // Grosse Luecke (Display war aus) verwirft den alten Verlauf
  { Druckverlauf v; for (int i = 0; i < 12; ++i) v.add(i * 600, 1000.0F);
    v.add(12 * 600 + 7200, 1000.0F);
    pruefe(v.anzahl() == 1, "Luecke: Verlauf neu"); }
  // Der Ring ueberlaeuft nicht: sehr lange Messung, nur die letzten 3 Stunden zaehlen
  { Druckverlauf v; int32_t t = 0;
    for (int i = 0; i < 200; ++i, t += 600) v.add(t, 1000.0F + (i < 100 ? 0.0F : -(i - 100) * 0.1F));   // erst flach, dann -0,6 hPa/h
    const Ergebnis r = v.bewerte(t - 600);
    pruefe(v.anzahl() <= Druckverlauf::kMax, "Ring begrenzt");
    pruefe(r.tendenz == Tendenz::Gleich || r.tendenz == Tendenz::Schlechter, "lange Messung liefert Aussage");
    nahe("letzte 3 h: -0,6 hPa/h", r.dp3, -1.8F, 0.3F); }
  // Rueckwaerts laufende Zeit wird abgewiesen
  { Druckverlauf v; v.add(1000, 1000.0F); pruefe(!v.add(500, 1000.0F), "Zeit rueckwaerts"); }

  if (fehler == 0) printf("  test_wetter: alle Pruefungen bestanden\n");
  return fehler ? 1 : 0;
}
