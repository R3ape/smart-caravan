// Testmodus (Testmodus.h): laeuft ab und veraendert nur die uebergebene Kopie.
#include <cstdio>
#include "Testmodus.h"

static int fehler = 0;
#define PRUEFE(bed) do { if (!(bed)) { std::printf("FEHLER Zeile %d: %s\n", __LINE__, #bed); ++fehler; } } while (0)

int main() {
  testmodus::Stand s;
  Telemetry t;
  t.outsideC = 15;
  s.anwenden(t, 1000);
  PRUEFE(t.outsideC == 15 && !t.sensorOnline);     // aus: nichts veraendert
  s.aussenC = -5; s.co2Ppm = 2100; s.landstromW = 2300;
  s.start(1000);
  s.anwenden(t, 2000);
  PRUEFE(t.sensorOnline && t.outsideC == -5 && t.co2Level == 2 && t.shoreCurrent > 9.9F);
  PRUEFE(s.aktiv(1000 + testmodus::kDauerMs - 1));
  PRUEFE(!s.aktiv(1000 + testmodus::kDauerMs));    // nach 10 Minuten von selbst aus
  PRUEFE(!s.an);
  if (fehler) { std::printf("%d Fehler\n", fehler); return 1; }
  std::printf("Testmodus: alles in Ordnung\n");
  return 0;
}
