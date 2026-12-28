// Prueft den schnellen Zeilenparser gegen die bisherige sscanf-Auswertung
// (Referenz) und gegen kaputte, leere und fremde Zeilen.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include "HistoryParse.h"

using namespace historyparse;
static int fehler = 0;
static void pruefe(bool ok, const char* was) { if (!ok) { ++fehler; printf("  FEHLER: %s\n", was); } }
static bool gleich(float a, float b) { return (std::isnan(a) && std::isnan(b)) || std::fabs(a - b) < 1e-4f; }

// Die bisherige Auswertung aus main.cpp, unveraendert als Referenz.
static bool referenz(const char* line, long long start, long long now, Zeile& z) {
  unsigned long uptime; long long epoch; int valid;
  float inside, outside, awning, pitch, roll, water, waterPct, batteryV, solar, shore;
  int off = 0;
  const int n = sscanf(line, "%lu;%lld;%d;%f;%f;%f;%f;%f;%f;%f;%f;%f;%f%n",
                       &uptime, &epoch, &valid, &inside, &outside, &awning,
                       &pitch, &roll, &water, &waterPct, &batteryV, &solar, &shore, &off);
  if (n != 13 || !valid || epoch < start || epoch > now) return false;
  // Angehaengte Felder nach Stelle: [0] Feuchte, [1] Taupunkt, [2] Akkustand, [3] Druck
  float soc = NAN, druck = NAN;
  { const char* q = line + off; int f = 0;
    while (*q == ';' && f < 4) {
      ++q; const char* e = q; while (*e && *e != ';' && *e != '\r' && *e != '\n') ++e;
      if (e != q) { if (f == 2) soc = strtof(q, nullptr); if (f == 3) druck = strtof(q, nullptr); }
      q = e; ++f;
    } }
  z.pressure = druck;
  z.uptime = uptime; z.epoch = epoch; z.gueltig = valid; z.inside = inside; z.outside = outside; z.awning = awning;
  z.pitch = pitch; z.roll = roll; z.water = water; z.waterPct = waterPct; z.batteryV = batteryV; z.solar = solar;
  z.shore = shore; z.batterySoc = soc;
  return true;
}

static void vergleiche(const char* zeile, long long von, long long bis, const char* name) {
  Zeile a, b;
  const bool ref = referenz(zeile, von, bis, a);
  const bool neu = lese(zeile, von, bis, b) == Ergebnis::Ok;
  if (ref != neu) { ++fehler; printf("  FEHLER: %s: Referenz %d, neu %d bei \"%s\"\n", name, ref, neu, zeile); return; }
  if (!ref) return;
  const bool ok = a.uptime == b.uptime && a.epoch == b.epoch && a.gueltig == b.gueltig &&
      gleich(a.inside, b.inside) && gleich(a.outside, b.outside) && gleich(a.awning, b.awning) &&
      gleich(a.pitch, b.pitch) && gleich(a.roll, b.roll) && gleich(a.water, b.water) &&
      gleich(a.waterPct, b.waterPct) && gleich(a.batteryV, b.batteryV) && gleich(a.solar, b.solar) &&
      gleich(a.shore, b.shore) && gleich(a.batterySoc, b.batterySoc) && gleich(a.pressure, b.pressure);
  if (!ok) { ++fehler; printf("  FEHLER: %s: Werte weichen ab bei \"%s\"\n", name, zeile); }
}

int main() {
  const long long von = 1700000000, bis = 1800000000;
  const char* faelle[] = {
    "1234;1750000000;1;21.40;12.30;18.00;1.20;-0.50;80.00;55.00;13.20;120.00;0.00;48.5;9.80;87.0",
    "1234;1750000000;1;21.40;12.30;18.00;1.20;-0.50;80.00;55.00;13.20;120.00;0.00;;;",
    "1234;1750000000;1;21.40;12.30;18.00;1.20;-0.50;80.00;55.00;13.20;120.00;0.00;;;87.0\r",
    "1234;1750000000;1;21.40;12.30;18.00;1.20;-0.50;80.00;55.00;13.20;120.00;0.00",
    "1234;1750000000;1;nan;nan;nan;0.00;0.00;nan;nan;nan;nan;nan;;;",
    "1234;1750000000;1;21.40;12.30;18.00;1.20;-0.50;80.00;55.00;13.20;120.00;-nan",
    "1234;1750000000;0;21.40;12.30;18.00;1.20;-0.50;80.00;55.00;13.20;120.00;0.00",          // ungueltig markiert
    "1234;1600000000;1;21.40;12.30;18.00;1.20;-0.50;80.00;55.00;13.20;120.00;0.00",          // zu alt
    "1234;1900000000;1;21.40;12.30;18.00;1.20;-0.50;80.00;55.00;13.20;120.00;0.00",          // zu neu
    "1234;1750000000;1;21.40;12.30",                                                         // abgeschnitten
    "uptime;epoch;gueltig;innen",                                                            // Kopfzeile
    "",
    ";;;;;",
    "1234;1750000000;1;21,40;12.30;18.00;1.20;-0.50;80.00;55.00;13.20;120.00;0.00",          // Komma statt Punkt
    "99999999;1750000123;1;-12.50;-20.00;5.00;0.00;0.00;0.00;0.00;12.00;0.00;2300.00;70.2;4.50;100.0",
    // mit Druckspalte (17 Felder), auch mit leeren Feldern davor und dahinter
    "1234;1750000000;1;21.40;12.30;18.00;1.20;-0.50;80.00;55.00;13.20;120.00;0.00;48.5;9.80;87.0;1013.2",
    "1234;1750000000;1;21.40;12.30;18.00;1.20;-0.50;80.00;55.00;13.20;120.00;0.00;;;;1008.4\r",
    "1234;1750000000;1;21.40;12.30;18.00;1.20;-0.50;80.00;55.00;13.20;120.00;0.00;48.5;9.80;87.0;",
    "1234;1750000000;1;21.40;12.30;18.00;1.20;-0.50;80.00;55.00;13.20;120.00;0.00;48.5;9.80;;1005.0",
  };
  for (const char* f : faelle) vergleiche(f, von, bis, "Fall");

  // Zeitfenster: Grenzen sind eingeschlossen
  Zeile z;
  pruefe(lese("1;100;1;1;1;1;1;1;1;1;1;1;1", 100, 200, z) == Ergebnis::Ok, "Untergrenze eingeschlossen");
  pruefe(lese("1;200;1;1;1;1;1;1;1;1;1;1;1", 100, 200, z) == Ergebnis::Ok, "Obergrenze eingeschlossen");
  pruefe(lese("1;99;1;1;1;1;1;1;1;1;1;1;1", 100, 200, z) == Ergebnis::AusserhalbFenster, "darunter ausserhalb");
  pruefe(lese("1;201;1;1;1;1;1;1;1;1;1;1;1", 100, 200, z) == Ergebnis::AusserhalbFenster, "darueber ausserhalb");
  // Zeilen ausserhalb des Fensters duerfen auch dann nicht auffallen, wenn der Rest kaputt ist
  pruefe(lese("1;50;kaputt", 100, 200, z) == Ergebnis::AusserhalbFenster, "ausserhalb zaehlt vor kaputtem Rest");
  pruefe(lese("1;150;kaputt", 100, 200, z) == Ergebnis::Ungueltig, "im Fenster, aber kaputt");
  pruefe(lese(nullptr, 0, 1, z) == Ergebnis::Ungueltig, "nullptr");

  // Akkustand nur aus dem letzten Feld, wenn es 16 Felder gibt
  lese("1;150;1;1;1;1;1;1;1;1;1;1;1;44.0;5.0;83.5", 100, 200, z);
  pruefe(gleich(z.batterySoc, 83.5f), "Akkustand gelesen");
  lese("1;150;1;1;1;1;1;1;1;1;1;1;1", 100, 200, z);
  pruefe(std::isnan(z.batterySoc), "kein Akkustand bei 13 Feldern");
  pruefe(std::isnan(z.pressure), "kein Druck bei 13 Feldern");
  // Mit Druckspalte: der Druck darf nicht fuer den Akkustand gehalten werden
  lese("1;150;1;1;1;1;1;1;1;1;1;1;1;44.0;5.0;83.5;1012.5", 100, 200, z);
  pruefe(gleich(z.batterySoc, 83.5f), "Akkustand bleibt bei 17 Feldern");
  pruefe(gleich(z.pressure, 1012.5f), "Druck gelesen");
  lese("1;150;1;1;1;1;1;1;1;1;1;1;1;44.0;5.0;83.5", 100, 200, z);
  pruefe(std::isnan(z.pressure), "kein Druck bei 16 Feldern");

  // Zufallstest gegen die Referenz: viele Zeilen, auch mit eingestreuten Fehlern
  srand(12345);
  for (int i = 0; i < 20000; ++i) {
    char l[256];
    const long long ep = 1700000000LL + (rand() % 200000000);
    const int art = rand() % 10;
    if (art == 0) snprintf(l, sizeof l, "%d;%lld;1;%.2f;%.2f;%.2f;%.2f;%.2f;%.2f;%.2f;%.2f;%.2f", rand(), ep, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0);
    else if (art == 1) snprintf(l, sizeof l, "%d;%lld;1;;;;;;;;;;;;;", rand(), ep);
    else snprintf(l, sizeof l, "%d;%lld;%d;%.2f;%.2f;%.2f;%.2f;%.2f;%.2f;%.2f;%.2f;%.2f;%.2f;%.1f;%.2f;%.1f",
                  rand() % 100000, ep, (rand() % 12) != 0, (rand() % 9000) / 100.0 - 30, (rand() % 9000) / 100.0 - 30,
                  (rand() % 9000) / 100.0 - 30, (rand() % 400) / 100.0, (rand() % 400) / 100.0 - 2, (rand() % 10000) / 100.0,
                  (rand() % 10000) / 100.0, (rand() % 1500) / 100.0, (rand() % 40000) / 100.0, (rand() % 300000) / 100.0,
                  (rand() % 1000) / 10.0, (rand() % 3000) / 100.0, (rand() % 1000) / 10.0);
    if (rand() % 2) { const size_t len = strlen(l); snprintf(l + len, sizeof l - len, ";%.1f", 950.0 + (rand() % 1000) / 10.0); }
    vergleiche(l, 1750000000, 1760000000, "Zufall");
  }
  if (fehler == 0) printf("  test_historyparse: alle Pruefungen bestanden\n");
  return fehler ? 1 : 0;
}
