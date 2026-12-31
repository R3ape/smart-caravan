// Rechenregeln der IR-Steuerung (IrLogik.h).
#include <cstdio>
#include "IrLogik.h"
using namespace irlogik;

static int fehler = 0;
#define PRUEFE(bed) do { if (!(bed)) { std::printf("FEHLER Zeile %d: %s\n", __LINE__, #bed); ++fehler; } } while (0)

int main() {
  uint16_t a[20], b[20];
  for (int i = 0; i < 20; ++i) { a[i] = i % 2 ? 1600 : 560; b[i] = static_cast<uint16_t>(a[i] + 100); }
  PRUEFE(gleich(a, 20, b, 20));
  PRUEFE(!gleich(a, 20, b, 18));
  PRUEFE(!gleich(a, 10, b, 10));                 // zu kurz
  b[5] = 560;                                    // Null statt Eins
  PRUEFE(!gleich(a, 20, b, 20));
  b[5] = 1700; mitteln(a, b, 20);
  PRUEFE(a[0] == 610 && a[5] == 1650);

  PRUEFE(sperreRest(false, 0) == 0);
  PRUEFE(sperreRest(true, 0) == kSperreMs);
  PRUEFE(sperreRest(true, kSperreMs - 1) == 1 && sperreRest(true, kSperreMs) == 0);

  Beobachtung o;
  o.start(1000, 100.0F);
  o.takt(2000, 200.0F, 250.0F);
  PRUEFE(o.stand == Reaktion::Wartet);
  o.takt(60000, 400.0F, 250.0F);
  PRUEFE(o.stand == Reaktion::Gestartet);
  o.start(1000, 100.0F);
  o.takt(1000 + kReaktionMs, 120.0F, 250.0F);
  PRUEFE(o.stand == Reaktion::NichtErkannt);
  o.start(1000, NAN);                            // ohne Shelly keine Aussage
  PRUEFE(o.stand == Reaktion::Keine);
  if (fehler) { std::printf("%d Fehler\n", fehler); return 1; }
  std::printf("IR-Regeln: alles in Ordnung\n");
  return 0;
}
