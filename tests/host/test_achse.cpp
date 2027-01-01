// Werteachse des Verlaufsdiagramms (Achse.h).
#include <cstdio>
#include "Achse.h"

static int fehler = 0;
#define PRUEFE(bed) do { if (!(bed)) { std::printf("FEHLER Zeile %d: %s\n", __LINE__, #bed); ++fehler; } } while (0)

static bool passt(const achse::Achse& a, float mn, float mx) { return a.unten <= mn && a.oben() >= mx; }

int main() {
  auto druck = achse::berechne(9820, 9970, 10);          // 982..997 hPa in Zehnteln
  PRUEFE(passt(druck, 9820, 9970));
  PRUEFE(druck.schritt == 50);
  auto kalt = achse::berechne(-55, 12, 5);               // -5,5..1,2 Grad
  PRUEFE(passt(kalt, -55, 12));
  auto gleich = achse::berechne(54, 54, 5);              // 5,4 Grad ohne Aenderung
  PRUEFE(passt(gleich, 54, 54));
  PRUEFE(gleich.unten < 54 && gleich.oben() > 54);
  auto voll = achse::berechne(100, 100, 1, 0, 100);      // Batterie dauerhaft 100 %
  PRUEFE(voll.oben() == 100 && voll.unten >= 0);
  auto leer = achse::berechne(0, 0, 5, 0);               // kein Solarertrag
  PRUEFE(leer.unten == 0 && leer.oben() > 0);
  for (int mn = -400; mn < 400; mn += 13)
    for (int w = 0; w < 900; w += 37) {
      auto a = achse::berechne(mn, mn + w, 5);
      PRUEFE(passt(a, mn, mn + w) && a.schritt >= 5);
    }
  std::printf(fehler ? "%d Fehler\n" : "ok\n", fehler);
  return fehler ? 1 : 0;
}
