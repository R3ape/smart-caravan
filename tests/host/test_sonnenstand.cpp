// Prueft die Sonnenzeiten gegen bekannte Werte (Almanach, auf die Minute
// gerundet) und die Nachtlogik inklusive Mitternachtsuebergang und Polargebieten.
#include <cstdio>
#include <cstdlib>
#include "Sonnenstand.h"

using namespace sonnenstand;

static int fehler = 0;
static void pruefe(bool ok, const char* was) {
  if (!ok) { ++fehler; printf("  FEHLER: %s\n", was); }
}
static void nahe(int ist, int soll, int toleranz, const char* was) {
  if (std::abs(ist - soll) > toleranz) {
    ++fehler;
    printf("  FEHLER: %s: %02d:%02d statt %02d:%02d\n", was, ist / 60, ist % 60, soll / 60, soll % 60);
  }
}
static int hm(int h, int m) { return h * 60 + m; }

int main() {
  // Tag des Jahres: 21.6. = 172, 21.12. = 355 (kein Schaltjahr)
  // Berlin 52,52 N 13,405 O. Sommerzeit +120, Winterzeit +60.
  Zeiten z = berechne(172, 52.52, 13.405, 120);
  pruefe(z.art == Art::Normal, "Berlin Sommer normal");
  nahe(z.aufgangMin, hm(4, 43), 4, "Berlin 21.6. Aufgang");
  nahe(z.untergangMin, hm(21, 33), 4, "Berlin 21.6. Untergang");
  z = berechne(355, 52.52, 13.405, 60);
  nahe(z.aufgangMin, hm(8, 15), 4, "Berlin 21.12. Aufgang");
  nahe(z.untergangMin, hm(15, 54), 4, "Berlin 21.12. Untergang");

  // Muenchen 48,14 N 11,58 O im Winter
  z = berechne(355, 48.14, 11.58, 60);
  nahe(z.aufgangMin, hm(8, 0), 4, "Muenchen 21.12. Aufgang");
  nahe(z.untergangMin, hm(16, 24), 4, "Muenchen 21.12. Untergang");

  // Aequator, Tagundnachtgleiche: etwa 06:00 bis 18:10 (UTC, Laenge 0)
  z = berechne(80, 0.0, 0.0, 0);
  nahe(z.aufgangMin, hm(6, 4), 5, "Aequator Aufgang");
  nahe(z.untergangMin, hm(18, 11), 5, "Aequator Untergang");

  // Tag wird im Sommer laenger als im Winter (Berlin)
  const Zeiten s = berechne(172, 52.52, 13.405, 120), w = berechne(355, 52.52, 13.405, 60);
  pruefe((s.untergangMin - s.aufgangMin) > (w.untergangMin - w.aufgangMin) + 6 * 60, "Sommertag > Wintertag + 6 h");

  // Polargebiete (Tromso 69,65 N)
  pruefe(berechne(172, 69.65, 18.96, 120).art == Art::Polartag, "Tromso Mittsommer: Polartag");
  pruefe(berechne(355, 69.65, 18.96, 60).art == Art::Polarnacht, "Tromso Mittwinter: Polarnacht");
  pruefe(berechne(172, -69.65, 18.96, 120).art == Art::Polarnacht, "Suedhalbkugel gespiegelt");
  pruefe(istNacht(berechne(172, 69.65, 18.96, 120), hm(2, 0), 30) == false, "Polartag: nie Nacht");
  pruefe(istNacht(berechne(355, 69.65, 18.96, 60), hm(12, 0), 30) == true, "Polarnacht: immer Nacht");

  // Nachtlogik Berlin Sommer: Untergang 21:33, Aufgang 04:43
  const Zeiten b = berechne(172, 52.52, 13.405, 120);
  pruefe(istNacht(b, hm(12, 0), 0) == false, "Mittag ist nicht dunkel");
  pruefe(istNacht(b, hm(23, 0), 0) == true, "23 Uhr ist dunkel");
  pruefe(istNacht(b, hm(2, 0), 0) == true, "2 Uhr ist dunkel (ueber Mitternacht)");
  pruefe(istNacht(b, hm(21, 40), 0) == true, "kurz nach Untergang dunkel ohne Vorlauf");
  pruefe(istNacht(b, hm(21, 40), 30) == false, "mit 30 min Vorlauf noch hell");
  pruefe(istNacht(b, hm(22, 10), 30) == true, "mit 30 min Vorlauf danach dunkel");
  pruefe(istNacht(b, hm(4, 20), 30) == false, "30 min vor Aufgang wieder hell");
  pruefe(istNacht(b, hm(4, 10), 0) == true, "ohne Vorlauf noch dunkel vor Aufgang");

  // Nachtlogik Winter: dunkel ab 16:xx, hell ab 08:xx
  const Zeiten ww = berechne(355, 52.52, 13.405, 60);
  pruefe(istNacht(ww, hm(17, 0), 0) == true, "Winter 17 Uhr dunkel");
  pruefe(istNacht(ww, hm(9, 0), 0) == false, "Winter 9 Uhr hell");
  pruefe(istNacht(ww, hm(7, 0), 0) == true, "Winter 7 Uhr dunkel");

  // Versatz zu UTC wird korrekt umgeschlagen (Laenge weit im Westen, Ergebnis nach Mitternacht)
  z = berechne(172, 40.0, -120.0, 0);   // Kalifornien in UTC: Untergang nach 24 Uhr UTC
  pruefe(z.untergangMin >= 0 && z.untergangMin < 1440 && z.aufgangMin >= 0 && z.aufgangMin < 1440,
         "Minuten bleiben in 0..1439");

  // Ortsliste: alle Eintraege plausibel (Europa, Namen vorhanden)
  pruefe(kOrtAnzahl >= 10, "Ortsliste hat Eintraege");
  for (int i = 0; i < kOrtAnzahl; ++i) {
    const Ort& o = ort(i);
    pruefe(o.name && o.name[0], "Ort hat Namen");
    pruefe(o.breite > 35.0 && o.breite < 68.0 && o.laenge > -10.0 && o.laenge < 25.0, "Ort liegt in Europa");
    pruefe(berechne(355, o.breite, o.laenge, 60).art == Art::Normal, "Ort hat im Winter Sonnenauf- und -untergang");
  }
  pruefe(ort(-1).name == ort(1).name && ort(999).name == ort(1).name, "ungueltiger Index -> Vorgabe");
  // Im Winter geht die Sonne im Sueden spaeter unter als im hohen Norden.
  const Zeiten sued = berechne(355, ort(12).breite, ort(12).laenge, 60);   // Suedspanien
  const Zeiten nord = berechne(355, ort(8).breite, ort(8).laenge, 60);     // Suednorwegen
  pruefe(sued.untergangMin - sued.aufgangMin > nord.untergangMin - nord.aufgangMin + 3 * 60,
         "Suedspanien hat im Winter laengeren Tag als Suednorwegen");

  if (fehler == 0) printf("  test_sonnenstand: alle Pruefungen bestanden\n");
  return fehler ? 1 : 0;
}
