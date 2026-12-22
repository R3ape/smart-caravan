// Prueft die Mopeka-Dekodierung (sensor-esp/include/MopekaDecode.h) OHNE Sensor.
// Die Erwartungswerte sind unabhaengig von Hand gerechnet (siehe Kommentare),
// nicht aus dem Code abgeleitet.
#include <cstdio>
#include <cstring>
#include <cmath>
#include "MopekaDecode.h"

static int fehler = 0;
#define PRUEFE(bed, was) do { if (bed) printf("  ok  %s\n", was); \
  else { printf("  FEHLER %s  (Zeile %d)\n", was, __LINE__); ++fehler; } } while (0)
static bool nahe(float a, float b, float tol) { return fabsf(a - b) <= tol; }

// 12 Byte wie NimBLE sie liefert: ID 59 00 + 10 Nutzbytes.
static void paket(uint8_t out[12], uint8_t hw, uint8_t batt, uint8_t temp,
                  uint16_t zeit, uint8_t qualitaet) {
  const uint16_t b34 = static_cast<uint16_t>((zeit & 0x3FFF) | (qualitaet << 14));
  const uint8_t p[12] = {0x59, 0x00, hw, batt, temp,
                         static_cast<uint8_t>(b34 & 0xFF), static_cast<uint8_t>(b34 >> 8),
                         0x01, 0x02, 0x03, 0x04, 0x05};
  memcpy(out, p, 12);
}

int main() {
  using namespace mopeka;
  uint8_t p[12];
  Reading r;

  // --- Beispielpaket: 3,0 V, 20 Grad C, Laufzeit 1000, Qualitaet 3 ------------
  // Batterie: 0x60 = 96 -> 96/32 = 3,000 V
  // Temperatur: Rohwert 60 (0x3C) -> 60-40 = 20 Grad C
  // Hoehe: t = 60 (ROHWERT) -> Faktor 0,573045 - 0,16932 - 0,01926 = 0,384465
  //        1000 * 0,384465 = 384,465 mm
  paket(p, 0x03, 0x60, 0x3C, 1000, 3);
  PRUEFE(decode(p, 12, r) == Result::Ok, "Beispielpaket dekodiert");
  PRUEFE(r.hardwareId == 0x03, "Hardware-ID 0x03");
  PRUEFE(nahe(r.batteryV, 3.0F, 0.001F), "Batterie 3,0 V");
  PRUEFE(r.tempC == 20 && r.rawTemp == 60, "Temperatur 20 Grad C, Rohwert 60");
  PRUEFE(r.rawTime == 1000 && r.quality == 3, "Laufzeit 1000, Qualitaet 3");
  PRUEFE(nahe(r.heightMm, 384.465F, 0.01F), "Hoehe 384,465 mm (Rohwert-Temperatur)");
  // Die naheliegende Falle: t in Grad C einsetzen. Muss deutlich abweichen.
  const float falsch = 1000 * (0.573045F - 0.002822F * 20 - 0.00000535F * 400);
  PRUEFE(fabsf(r.heightMm - falsch) > 100.0F, "Grad-C-Falle waere >100 mm daneben");

  // --- Tasten-Bit (Bit 7 von Byte 2) darf Temperatur und Hoehe nicht aendern ---
  paket(p, 0x03, 0x60, 0xBC, 1000, 3);
  PRUEFE(decode(p, 12, r) == Result::Ok && r.tempC == 20 && nahe(r.heightMm, 384.465F, 0.01F),
         "Bit 7 in Byte 2 wird ausmaskiert");
  // Bit 7 in Byte 1 genauso (ESPHome maskiert 0x7F)
  paket(p, 0x03, 0xE0, 0x3C, 1000, 3);
  PRUEFE(decode(p, 12, r) == Result::Ok && nahe(r.batteryV, 3.0F, 0.001F),
         "Bit 7 in Byte 1 wird ausmaskiert");

  // --- Ablehnung ---------------------------------------------------------------
  const uint8_t gut[4] = {0x03, 0x06, 0x08, 0x0C};
  for (uint8_t hw : gut) { paket(p, hw, 0x60, 0x3C, 500, 3); PRUEFE(decode(p, 12, r) == Result::Ok, "bekannte Hardware-ID"); }
  const uint8_t schlecht[4] = {0x00, 0x04, 0x05, 0x07};
  for (uint8_t hw : schlecht) { paket(p, hw, 0x60, 0x3C, 500, 3); PRUEFE(decode(p, 12, r) == Result::UnsupportedHardware, "unbekannte/abgelehnte Hardware-ID"); }
  paket(p, 0x03, 0x60, 0x3C, 500, 3); p[0] = 0xE1; p[1] = 0x02;   // Victron
  PRUEFE(decode(p, 12, r) == Result::WrongId, "fremde Hersteller-ID abgelehnt");
  paket(p, 0x03, 0x60, 0x3C, 500, 3);
  PRUEFE(decode(p, 11, r) == Result::WrongLength, "zu kurz abgelehnt");
  uint8_t lang[13]; memcpy(lang, p, 12); lang[12] = 0;
  PRUEFE(decode(lang, 13, r) == Result::WrongLength, "zu lang abgelehnt");
  PRUEFE(decode(nullptr, 12, r) == Result::WrongLength, "Nullzeiger abgelehnt");

  // --- Grenzwerte der Felder ----------------------------------------------------
  paket(p, 0x03, 0x7F, 0x7F, 0x3FFF, 0);
  PRUEFE(decode(p, 12, r) == Result::Ok && r.rawTime == 0x3FFF && r.quality == 0 && r.tempC == 87,
         "Maximalwerte: 14 Bit Laufzeit, Qualitaet 0, 87 Grad C");

  // --- Batterieprozent (ESPHome: (V-2,2)/0,65) --------------------------------------
  PRUEFE(batteryPercent(3.0F) == 100, "3,0 V -> 100 %");
  PRUEFE(batteryPercent(2.2F) == 0, "2,2 V -> 0 %");
  PRUEFE(batteryPercent(2.0F) == 0, "unter 2,2 V -> 0 %");
  PRUEFE(batteryPercent(2.525F) == 50, "2,525 V -> 50 %");

  // --- Prozent aus Hoehe ----------------------------------------------------------
  PRUEFE(nahe(percentFromHeight(150, 50, 250), 50.0F, 0.01F), "Mitte -> 50 %");
  PRUEFE(percentFromHeight(300, 50, 250) == 100.0F, "ueber voll -> 100 %");
  PRUEFE(percentFromHeight(10, 50, 250) == 0.0F, "unter leer -> 0 %");
  PRUEFE(std::isnan(percentFromHeight(150, 250, 250)), "voll == leer -> NAN");
  PRUEFE(std::isnan(percentFromHeight(150, 250, 50)), "voll < leer -> NAN");

  // --- Zustand: Sensorwahl, Qualitaet, Median, Timeout -------------------------------
  const uint8_t ziel[6] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
  const uint8_t fremd[6] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
  State s;
  paket(p, 0x03, 0x60, 0x3C, 1000, 3);
  PRUEFE(!s.feed(ziel, p, 12, -60, 1000), "ohne gewaehlten Sensor wird nichts angenommen");
  s.setTarget(ziel);
  PRUEFE(!s.feed(fremd, p, 12, -50, 1000), "fremder Mopeka wird ignoriert");
  PRUEFE(!s.snapshot(1000).seen, "nach fremdem Paket: nichts gesehen");
  PRUEFE(s.feed(ziel, p, 12, -63, 2000), "gewaehlter Sensor wird angenommen");
  auto a = s.snapshot(2000);
  PRUEFE(a.valid && nahe(a.heightMm, 384.465F, 0.01F) && a.rssi == -63, "gueltig, Hoehe und RSSI");

  // schlechte Qualitaet: Hoehe verworfen, Batterie/Temperatur aktualisiert
  paket(p, 0x03, 0x50, 0x46, 2000, 1);      // 2,5 V, 30 Grad C, Qualitaet 1
  PRUEFE(s.feed(ziel, p, 12, -70, 3000), "Paket schlechter Qualitaet wird gelesen ...");
  a = s.snapshot(3000);
  PRUEFE(nahe(a.heightMm, 384.465F, 0.01F), "... aber die Hoehe bleibt unveraendert");
  PRUEFE(a.quality == 1 && a.tempC == 30 && nahe(a.batteryV, 2.5F, 0.001F), "Status aus dem schlechten Paket");
  PRUEFE(a.ageMs == 1000, "Alter zaehlt ab der letzten GUTEN Messung");

  // Median: Ausreisser springt nicht durch
  s.setTarget(ziel);
  const uint16_t zeiten[5] = {1000, 1002, 1001, 5000, 999};   // ein Ausreisser
  for (int i = 0; i < 5; ++i) { paket(p, 0x03, 0x60, 0x3C, zeiten[i], 3); s.feed(ziel, p, 12, -60, 10000 + i * 1000); }
  a = s.snapshot(15000);
  // sortiert: 999, 1000, 1001, 1002, 5000 -> Median 1001 -> 1001 * 0,384465
  PRUEFE(nahe(a.heightMm, 1001 * 0.384465F, 0.05F), "Median ueber 5 Werte ignoriert den Ausreisser");

  // Timeout
  PRUEFE(s.snapshot(14000 + kTimeoutMs).valid, "knapp vor 30 Minuten noch gueltig");
  PRUEFE(!s.snapshot(14001 + kTimeoutMs).valid, "nach 30 Minuten: keine Daten");
  PRUEFE(s.snapshot(14001 + kTimeoutMs).seen, "... aber der Sensor wurde schon einmal gesehen");

  // nach langem Schweigen beginnt der Puffer neu
  paket(p, 0x03, 0x60, 0x3C, 2000, 3);
  s.feed(ziel, p, 12, -60, 14000 + kTimeoutMs + 5000);
  a = s.snapshot(14000 + kTimeoutMs + 5000);
  PRUEFE(a.valid && nahe(a.heightMm, 2000 * 0.384465F, 0.05F), "neuer Wert nach Funkstille ohne alte Beimischung");

  // Umlauf des 32-Bit-Zaehlers (millis nach ~49 Tagen)
  s.setTarget(ziel);
  paket(p, 0x03, 0x60, 0x3C, 1000, 3);
  s.feed(ziel, p, 12, -60, 0xFFFFFF00u);
  a = s.snapshot(0x00000100u);
  PRUEFE(a.valid && a.ageMs == 0x200u, "Zaehlerueberlauf rechnet richtig");

  // Wahl eines anderen Sensors loescht den Zustand
  const uint8_t keiner[6] = {0, 0, 0, 0, 0, 0};
  s.setTarget(keiner);
  PRUEFE(!s.hasTarget() && !s.snapshot(0).seen, "Auswahl aufgehoben -> kein Zustand");

  if (fehler) { printf("test_mopeka: %d Fehler\n", fehler); return 1; }
  printf("test_mopeka: alles in Ordnung\n");
  return 0;
}
