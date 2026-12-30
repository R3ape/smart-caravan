// Host-Test: Laengenpruefung des OTA-Sammelpakets.
#include <cstdio>
#include "OtaBundle.h"

static int fehler = 0;
#define PRUEFE(bed) do { if (!(bed)) { std::printf("FEHLER Zeile %d: %s\n", __LINE__, #bed); ++fehler; } } while (0)

static OtaBundleHeader kopf(uint32_t s, uint32_t d) {
  OtaBundleHeader h; memcpy(h.magic, "SCB1", 4); h.sensorBytes = s; h.displayBytes = d; return h;
}

int main() {
  const uint32_t K = 300, SMAX = 0x1E0000, DMAX = 0x300000;
  const uint32_t s = K + 760480, d = K + 2505760;
  PRUEFE(otaBundleSizesValid(kopf(s, d), 12ull + s + d, K, SMAX, DMAX));
  // Dateigroesse muss exakt stimmen (zu kurz = Upload abgebrochen, zu lang = Anhang)
  PRUEFE(!otaBundleSizesValid(kopf(s, d), 12ull + s + d - 1, K, SMAX, DMAX));
  PRUEFE(!otaBundleSizesValid(kopf(s, d), 12ull + s + d + 1, K, SMAX, DMAX));
  // Teilpakete zu klein oder ueber der Obergrenze
  PRUEFE(!otaBundleSizesValid(kopf(K, d), 12ull + K + d, K, SMAX, DMAX));
  PRUEFE(!otaBundleSizesValid(kopf(s, K + 100), 12ull + s + K + 100, K, SMAX, DMAX));
  PRUEFE(!otaBundleSizesValid(kopf(K + SMAX + 1, d), 12ull + K + SMAX + 1 + d, K, SMAX, DMAX));
  PRUEFE(!otaBundleSizesValid(kopf(s, K + DMAX + 1), 12ull + s + K + DMAX + 1, K, SMAX, DMAX));
  // Obergrenze selbst ist erlaubt
  PRUEFE(otaBundleSizesValid(kopf(K + SMAX, K + DMAX), 12ull + K + SMAX + K + DMAX, K, SMAX, DMAX));
  // Ueberlauf: zwei riesige Laengen duerfen nicht zu einer kleinen Summe werden
  PRUEFE(!otaBundleSizesValid(kopf(0xFFFFFF00u, 0xFFFFFF00u), 100, K, SMAX, DMAX));
  // Falsche Kennung
  OtaBundleHeader f = kopf(s, d); f.magic[3] = '2';
  PRUEFE(!otaBundleSizesValid(f, 12ull + s + d, K, SMAX, DMAX));
  PRUEFE(otaIsBundle("SCB1") && !otaIsBundle("SCU1"));

  if (fehler) { std::printf("%d Fehler\n", fehler); return 1; }
  std::printf("test_otabundle: alle Pruefungen bestanden\n");
  return 0;
}
