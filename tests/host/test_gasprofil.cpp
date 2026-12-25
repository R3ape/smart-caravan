// Prueft die Startwerte und die Groessenzuordnung der Gas-Flaschenprofile.
#include <cstdio>
#include <cmath>
#include "GasProfil.h"

using namespace gasprofil;

static int fehler = 0;
static void pruefe(bool ok, const char* was) {
  if (!ok) { ++fehler; printf("  FEHLER: %s\n", was); }
}
static void nahe(const char* was, float ist, float soll, float tol) {
  if (!(fabsf(ist - soll) <= tol)) { ++fehler; printf("  FEHLER %s: %.2f, erwartet %.2f (+-%.2f)\n", was, ist, soll, tol); }
}

int main() {
  // Groessenzuordnung
  pruefe(groessenIndex(5.0F) == 0, "5 kg -> 0");
  pruefe(groessenIndex(11.0F) == 1, "11 kg -> 1");
  pruefe(groessenIndex(11.04F) == 1, "11,04 kg noch 11");
  pruefe(groessenIndex(33.0F) == -1, "33 kg gibt es nicht mehr");
  pruefe(groessenIndex(7.5F) == -1, "7,5 kg ist keine Profilgroesse");
  pruefe(groessenIndex(NAN) == -1, "NAN ist keine Groesse");

  // Startwerte: 11 kg voll ist an der Flasche des Nutzers mit 346 mm gemessen.
  const Hoehen h11 = startwerte(11);
  nahe("11 kg voll", h11.vollMm, 346.0F, 3.0F);
  nahe("11 kg leer", h11.leerMm, 25.0F, 1.0F);
  const Hoehen h5 = startwerte(5);
  nahe("5 kg voll", h5.vollMm, 276.0F, 4.0F);
  nahe("5 kg leer", h5.leerMm, 25.0F, 1.0F);
  pruefe(brauchbar(h5.leerMm, h5.vollMm), "5 kg Startwerte brauchbar");
  pruefe(brauchbar(h11.leerMm, h11.vollMm), "11 kg Startwerte brauchbar");
  pruefe(h11.vollMm > h5.vollMm, "die groessere Flasche ist hoeher gefuellt");

  // brauchbar
  pruefe(!brauchbar(100.0F, 100.5F), "zu nah beieinander");
  pruefe(!brauchbar(200.0F, 100.0F), "voll unter leer");
  pruefe(!brauchbar(NAN, 300.0F), "NAN leer");
  pruefe(!brauchbar(-1.0F, 300.0F), "negativ");
  pruefe(!brauchbar(0.0F, 3000.0F), "ueber 2 m");
  pruefe(brauchbar(0.0F, 300.0F), "0 als leer ist erlaubt");

  if (fehler) { printf("test_gasprofil: %d Fehler\n", fehler); return 1; }
  printf("test_gasprofil: ok\n");
  return 0;
}
