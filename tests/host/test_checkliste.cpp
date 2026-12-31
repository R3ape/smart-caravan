// Abfahrts-Checkliste (Checkliste.h).
#include <cstdio>
#include <cstring>
#include "Checkliste.h"
using namespace check;

static int fehler = 0;
#define PRUEFE(bed) do { if (!(bed)) { std::printf("FEHLER Zeile %d: %s\n", __LINE__, #bed); ++fehler; } } while (0)

int main() {
  Liste l;
  int f = 0, g = 0;
  l.fortschritt(f, g);
  PRUEFE(f == 0 && g == 14 && l.anzahl() == 14);
  PRUEFE(l.hake("truma", true) && !l.hake("gibtsnicht", true));
  l.fortschritt(f, g);
  PRUEFE(f == 1);

  // Ausblenden nimmt den Punkt aus dem Fortschritt
  PRUEFE(l.blende("vorzelt", true));
  l.fortschritt(f, g);
  PRUEFE(g == 13);

  // Landstrom: verbunden sperrt, getrennt hakt NICHT von selbst ab
  l.setzeStrom(Strom::Verbunden);
  Punkt p;
  PRUEFE(!l.hake("landstrom", true));
  PRUEFE(l.punkt(kLandstrom, p) && p.gesperrt && !p.an);
  l.setzeStrom(Strom::VermutlichGetrennt);
  PRUEFE(l.punkt(kLandstrom, p) && !p.gesperrt && !p.an);
  PRUEFE(l.hake("landstrom", true));
  l.setzeStrom(Strom::Verbunden);
  PRUEFE(l.haengtAmStrom() && l.punkt(kLandstrom, p) && !p.an);
  PRUEFE(l.hake("landstrom", false) && !l.haengtAmStrom());

  // Eigene Punkte
  PRUEFE(!l.neu("") && !l.neu("   ") && !l.neu("a\nb"));
  PRUEFE(l.neu("  Fahrradtr\xC3\xA4ger fest  "));
  PRUEFE(l.anzahl() == 15 && l.punkt(14, p) && p.eigen && !strcmp(p.id, "c1"));
  PRUEFE(!strcmp(p.name, "Fahrradtr\xC3\xA4ger fest"));
  PRUEFE(l.hake("c1", true));
  l.zuruecksetzen();
  l.fortschritt(f, g);
  PRUEFE(f == 0 && g == 14);
  PRUEFE(l.punkt(kAnzahlStandard - 1, p) && p.aus);   // Ausblenden bleibt
  PRUEFE(l.loesche("c1") && !l.loesche("c1") && !l.loesche("truma") && !l.loesche("c"));
  for (int i = 0; i < kEigeneMax; ++i) PRUEFE(l.neu("Punkt"));
  PRUEFE(!l.neu("zu viel"));
  char lang[kNameMax + 1];
  memset(lang, 'x', kNameMax); lang[kNameMax] = 0;
  l.loesche("c2");
  PRUEFE(!l.neu(lang));
  if (fehler) { std::printf("%d Fehler\n", fehler); return 1; }
  std::printf("Checkliste: alles in Ordnung\n");
  return 0;
}
