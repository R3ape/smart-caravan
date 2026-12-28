// Prueft die Mischregeln fuer Innen 1 (Sensor-Box und Display-Sensor).
#include <cstdio>
#include <cmath>
#include <cstdint>
#include "Innen.h"

static int fehler = 0;
static void nahe(const char* was, float ist, float soll, float tol = 0.001F) {
  if (!(fabsf(ist - soll) <= tol)) { printf("  FEHLER %s: %.3f, erwartet %.3f\n", was, ist, soll); ++fehler; }
}
static void leer(const char* was, float ist) {
  if (std::isfinite(ist)) { printf("  FEHLER %s: %.3f, erwartet kein Wert\n", was, ist); ++fehler; }
}

static innen::Quelle q(float t, float rh, float p) {
  innen::Quelle x; x.gueltig = true; x.tempC = t; x.feuchte = rh; x.druckHPa = p; return x;
}

int main() {
  using namespace innen;
  const Quelle box  = q(21.0F, 55.0F, 1013.0F);   // BME280 an der Sensor-Box
  const Quelle disp = q(23.0F, 48.0F, 1012.0F);   // BME280 am Display
  const Quelle dispBmp = q(23.0F, NAN, 1012.0F);  // BMP280: keine Feuchte
  Quelle aus;                                      // Sensor liefert nichts

  // --- Sensor-Box: Display-Sensor wird ignoriert ---
  Ergebnis e = mischen(SensorBox, box, disp);
  nahe("Box: Temp", e.tempC, 21.0F); nahe("Box: Feuchte", e.feuchte, 55.0F);
  nahe("Box: Feuchtetemp", e.feuchteTempC, 21.0F); nahe("Box: Druck", e.druckHPa, 1013.0F);
  e = mischen(SensorBox, aus, disp);
  leer("Box ausgefallen: Temp bleibt leer", e.tempC);

  // --- Mittelwert ---
  e = mischen(Mittelwert, box, disp);
  nahe("Mittel: Temp", e.tempC, 22.0F);
  nahe("Mittel: Feuchte vom Box-Sensor", e.feuchte, 55.0F);
  nahe("Mittel: Feuchtetemp ist die des Box-Sensors, NICHT der Mittelwert", e.feuchteTempC, 21.0F);
  nahe("Mittel: Druck", e.druckHPa, 1013.0F);
  e = mischen(Mittelwert, aus, disp);
  nahe("Mittel, Box weg: Temp vom Display", e.tempC, 23.0F);
  nahe("Mittel, Box weg: Feuchte vom Display", e.feuchte, 48.0F);
  nahe("Mittel, Box weg: Feuchtetemp", e.feuchteTempC, 23.0F);
  e = mischen(Mittelwert, box, aus);
  nahe("Mittel, Display weg: Temp von der Box", e.tempC, 21.0F);
  e = mischen(Mittelwert, aus, aus);
  leer("Mittel, beide weg", e.tempC); leer("Mittel, beide weg: Feuchte", e.feuchte);
  e = mischen(Mittelwert, q(21.0F, NAN, 1013.0F), dispBmp);  // zwei BMP280
  nahe("zwei BMP280: Temp", e.tempC, 22.0F); leer("zwei BMP280: keine Feuchte", e.feuchte);

  // --- nur Display ---
  e = mischen(NurDisplay, box, disp);
  nahe("Display: Temp", e.tempC, 23.0F); nahe("Display: Feuchte", e.feuchte, 48.0F);
  nahe("Display: Feuchtetemp", e.feuchteTempC, 23.0F); nahe("Display: Druck", e.druckHPa, 1012.0F);
  e = mischen(NurDisplay, box, dispBmp);   // BMP280: Feuchte kommt von der Box, mit DEREN Temperatur
  nahe("Display(BMP): Temp", e.tempC, 23.0F); nahe("Display(BMP): Feuchte von der Box", e.feuchte, 55.0F);
  nahe("Display(BMP): Feuchtetemp der Box", e.feuchteTempC, 21.0F);
  e = mischen(NurDisplay, box, aus);
  leer("Display ausgefallen: Temp bleibt leer, kein stilles Ersetzen", e.tempC);

  // --- Ungueltige Werte ---
  e = mischen(Mittelwert, q(-127.0F, 50.0F, 1013.0F), disp);
  nahe("Unsinniger Boxwert wird ignoriert", e.tempC, 23.0F);
  e = mischen(Mittelwert, q(NAN, NAN, NAN), disp);
  nahe("NAN-Box wird ignoriert", e.tempC, 23.0F);
  e = mischen(Mittelwert, q(21.0F, 140.0F, 1013.0F), disp);
  nahe("Feuchte ueber 100 % wird verworfen, Display liefert", e.feuchte, 48.0F);
  e = mischen(99, box, disp);   // unbekannter Modus faellt auf Sensor-Box zurueck
  nahe("Unbekannter Modus", e.tempC, 21.0F);

  if (fehler) { printf("test_innen: %d Fehler\n", fehler); return 1; }
  printf("test_innen: OK\n");
  return 0;
}
