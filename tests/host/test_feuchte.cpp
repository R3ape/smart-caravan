// Prueft die Feuchte-Physik gegen bekannte Werte aus Tabellenwerken.
#include <cstdio>
#include <cmath>
#include <cstdint>
#include "Feuchte.h"

static int fehler = 0;
static void nahe(const char* was, float ist, float soll, float toleranz) {
  if (!(fabsf(ist - soll) <= toleranz)) {
    printf("  FEHLER %s: %.3f, erwartet %.3f (+-%.3f)\n", was, ist, soll, toleranz);
    ++fehler;
  }
}
static void wahr(const char* was, bool b) {
  if (!b) { printf("  FEHLER %s\n", was); ++fehler; }
}

int main() {
  using namespace feuchte;

  // --- Saettigungsdampfdruck, Tabellenwerte ---
  nahe("es(0 C)",  saettigungsdruckHPa(0.0F),  6.11F,  0.05F);
  nahe("es(20 C)", saettigungsdruckHPa(20.0F), 23.39F, 0.15F);
  nahe("es(30 C)", saettigungsdruckHPa(30.0F), 42.46F, 0.30F);

  // --- Taupunkt ---
  nahe("Taupunkt 20 C / 100 %", taupunktC(20.0F, 100.0F), 20.00F, 0.05F);
  nahe("Taupunkt 20 C / 50 %",  taupunktC(20.0F,  50.0F),  9.26F, 0.10F);
  nahe("Taupunkt 25 C / 60 %",  taupunktC(25.0F,  60.0F), 16.69F, 0.15F);
  nahe("Taupunkt 5 C / 80 %",   taupunktC(5.0F,   80.0F),  1.91F, 0.15F);
  // Der Taupunkt kann die Lufttemperatur nie uebersteigen.
  wahr("Taupunkt <= Temperatur", taupunktC(18.0F, 99.0F) <= 18.0F + 1e-3F);

  // --- Absolute Feuchte ---
  nahe("abs 20 C / 50 %", absoluteFeuchteGm3(20.0F, 50.0F),  8.65F, 0.10F);
  nahe("abs 20 C / 100 %", absoluteFeuchteGm3(20.0F, 100.0F), 17.30F, 0.20F);
  nahe("abs 0 C / 100 %",  absoluteFeuchteGm3(0.0F, 100.0F),   4.85F, 0.10F);

  // --- Der Kernpunkt: relative Feuchte taeuscht ueber die Wassermenge ---
  // 80 % bei 5 Grad sind WENIGER Wasser als 50 % bei 20 Grad.
  wahr("80% bei 5 C < 50% bei 20 C",
       absoluteFeuchteGm3(5.0F, 80.0F) < absoluteFeuchteGm3(20.0F, 50.0F));

  // --- Lueften hilft: kalt draussen, feucht drinnen ---
  {
    const Lage l = bewerten(20.0F, 60.0F, 2.0F);
    wahr("kalt draussen -> Lueften hilft", l.lueftenHilft);
  }
  // --- Lueften hilft NICHT: draussen waermer als drinnen ---
  {
    const Lage l = bewerten(20.0F, 40.0F, 26.0F);
    wahr("warm draussen -> Lueften hilft nicht", !l.lueftenHilft);
  }

  // --- Stufen ---
  {
    // Trocken und mild: keine Gefahr.
    const Lage l = bewerten(21.0F, 40.0F, 15.0F);
    wahr("mild+trocken = Ok", l.stufe == Stufe::Ok);
  }
  {
    // Feucht drinnen, kalt draussen: die kalte Flaeche liegt unter dem Taupunkt.
    const Lage l = bewerten(21.0F, 75.0F, 0.0F);
    wahr("feucht+kalt = Akut", l.stufe == Stufe::Akut);
    wahr("dabei hilft Lueften", l.lueftenHilft);
  }
  {
    // Reserve muss mit der Stufe zusammenpassen.
    const Lage l = bewerten(21.0F, 75.0F, 0.0F);
    wahr("Akut heisst Reserve <= 0", l.reserveK <= 0.0F);
  }

  // --- Fehlende Werte duerfen NICHT warnen (BMP280 liefert keine Feuchte) ---
  {
    const Lage l = bewerten(21.0F, NAN, 5.0F);
    wahr("ohne Feuchte = Unbekannt", l.stufe == Stufe::Unbekannt);
  }
  {
    const Lage l = bewerten(21.0F, 50.0F, NAN);
    wahr("ohne Aussenwert = Unbekannt", l.stufe == Stufe::Unbekannt);
  }

  if (fehler) { printf("test_feuchte: %d Fehler\n", fehler); return 1; }
  printf("test_feuchte: alles in Ordnung\n");
  return 0;
}
