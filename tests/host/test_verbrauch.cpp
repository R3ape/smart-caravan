// Host-Test: Verbrauchszaehler fuer den Urlaubsmodus (Wasser, Gas).
#include <cstdio>
#include <cmath>
#include "Verbrauch.h"

static int fehler = 0;
#define PRUEFE(bed) do { if (!(bed)) { std::printf("FEHLER Zeile %d: %s\n", __LINE__, #bed); ++fehler; } } while (0)
static bool nah(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

using namespace verbrauch;

int main() {
  // Median
  { Fenster f; float m = 0; PRUEFE(!f.median(m));
    f.add(10); f.add(12); f.add(11); PRUEFE(f.median(m) && m == 11.0F);
    f.add(100); PRUEFE(f.median(m) && nah(m, 11.5F, 1e-4F));      // gerade Anzahl, Ausreisser stoert kaum
    f.add(NAN); PRUEFE(f.anzahl() == 4);                           // ungueltig wird nicht gezaehlt
    f.leeren(); PRUEFE(f.anzahl() == 0); }
  // Gleichmaessiger Verbrauch: 100 L -> 80 L in kleinen Schritten, jede Messung ein Fenster
  { Zaehler z; for (int l = 100; l >= 80; l -= 2) z.neuerWert((float)l, kWasserSchritt, kWasserGrenze);
    PRUEFE(nah(z.summe(), 20.0F, 0.01F)); }
  // Langsames Absinken unter der Schwelle geht nicht verloren (Bezug bleibt stehen)
  { Zaehler z; z.neuerWert(50.0F, 1.0F, 40.0F);
    for (int i = 1; i <= 9; ++i) z.neuerWert(50.0F - 0.1F * i, 1.0F, 40.0F);   // 0,9 L: noch nichts
    PRUEFE(z.summe() == 0.0F);
    z.neuerWert(48.9F, 1.0F, 40.0F);                                            // 1,1 L: jetzt gezaehlt
    PRUEFE(nah(z.summe(), 1.1F, 0.01F)); }
  // Rauschen um den Mittelwert zaehlt nicht
  { Zaehler z; z.neuerWert(60.0F, 1.0F, 40.0F);
    const float r[] = {60.4F, 59.7F, 60.3F, 59.8F, 60.2F, 59.6F, 60.4F};
    for (float v : r) z.neuerWert(v, 1.0F, 40.0F);
    PRUEFE(z.summe() == 0.0F); }
  // Nachfuellen: Anstieg zaehlt nicht, danach laeuft der Verbrauch ab der neuen Hoehe
  { Zaehler z; z.neuerWert(30.0F, 1.0F, 40.0F); z.neuerWert(25.0F, 1.0F, 40.0F);   // 5 L verbraucht
    z.neuerWert(95.0F, 1.0F, 40.0F);                                                 // aufgefuellt
    PRUEFE(nah(z.summe(), 5.0F, 0.01F));
    z.neuerWert(90.0F, 1.0F, 40.0F);                                                 // 5 L mehr
    PRUEFE(nah(z.summe(), 10.0F, 0.01F)); }
  // Entleeren (Abnahme ueber der Grenze) ist kein Verbrauch, der Bezug folgt trotzdem
  { Zaehler z; z.neuerWert(100.0F, 1.0F, 40.0F); z.neuerWert(10.0F, 1.0F, 40.0F);
    PRUEFE(z.summe() == 0.0F && z.basis() == 10.0F); }
  // Erster Wert setzt nur den Bezug; ungueltige Werte aendern nichts
  { Zaehler z; PRUEFE(!z.bekannt()); PRUEFE(!z.neuerWert(NAN, 1.0F, 40.0F)); PRUEFE(!z.bekannt());
    PRUEFE(z.neuerWert(42.0F, 1.0F, 40.0F) && z.bekannt() && z.summe() == 0.0F);
    PRUEFE(!z.neuerWert(NAN, 1.0F, 40.0F) && z.basis() == 42.0F); }
  // Neustart: Speicherstand wird fortgefuehrt, Unsinn wird abgefangen
  { Zaehler z; z.laden(12.5F, 33.0F); PRUEFE(nah(z.summe(), 12.5F, 1e-4F) && z.bekannt());
    z.neuerWert(31.0F, 1.0F, 40.0F); PRUEFE(nah(z.summe(), 14.5F, 1e-3F));
    Zaehler y; y.laden(NAN, NAN); PRUEFE(y.summe() == 0.0F && !y.bekannt());
    Zaehler w; w.laden(-5.0F, 20.0F); PRUEFE(w.summe() == 0.0F); }
  // Neuer Urlaub setzt alles zurueck
  { Zaehler z; z.laden(9.0F, 40.0F); z.neuBeginnen(); PRUEFE(z.summe() == 0.0F && !z.bekannt()); }
  // Gas: 11-kg-Flasche, 0,35 kg ueber zwei Tage in Fenstern, Flaschenwechsel dazwischen
  { Zaehler g; float kg = 8.0F;
    g.neuerWert(kg, kGasSchritt, kGasGrenze);
    for (int i = 0; i < 20; ++i) { kg -= 0.05F; g.neuerWert(kg, kGasSchritt, kGasGrenze); }   // 1,0 kg abgenommen
    PRUEFE(nah(g.summe(), 1.0F, 0.1F));                                                       // Aufloesung der Schwelle
    g.neuerWert(10.8F, kGasSchritt, kGasGrenze);                                              // neue Flasche
    const float vorher = g.summe(); PRUEFE(nah(vorher, 1.0F, 0.1F));
    g.neuerWert(10.5F, kGasSchritt, kGasGrenze); PRUEFE(nah(g.summe(), vorher + 0.3F, 0.01F)); }

  if (fehler) { std::printf("%d Fehler\n", fehler); return 1; }
  std::printf("test_verbrauch: alle Pruefungen bestanden\n");
  return 0;
}
