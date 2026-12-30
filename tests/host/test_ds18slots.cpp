// Prueft die Zuordnung der DS18B20 zu "Aussen" und "Vorzelt", vor allem den Fall mit nur einem Fuehler
// (er wurde frueher als Kabelbruch gewertet und immer wieder vergessen).
#include <cstdio>
#include <cstring>
#include "Ds18Slots.h"

static int fehler = 0;
static void pruefe(bool ok, const char* was) { if (!ok) { ++fehler; printf("  FEHLER: %s\n", was); } }

static const uint8_t A[8] = {0x28, 0xC3, 0xF1, 0x1A, 0, 0, 0, 0x90};
static const uint8_t B[8] = {0x28, 0x11, 0x22, 0x33, 0, 0, 0, 0x55};
static const uint8_t C[8] = {0x28, 0x99, 0x88, 0x77, 0, 0, 0, 0x44};
static const uint8_t NIX[8] = {0};

int main() {
  uint8_t bus[8][8] = {};

  // Ein Fuehler, nichts zugeordnet: er ist "Aussen", Vorzelt ist nicht belegt, kein Fehler, nichts zuzuordnen.
  memcpy(bus[0], A, 8);
  auto p = ds18::verteile(bus, 1, NIX, NIX);
  pruefe(p.aussen == 0 && p.vorzelt == ds18::KEINER, "ein Fuehler: Aussen=0, Vorzelt frei");
  pruefe(!p.aussenFehlt && !p.vorzeltFehlt, "ein Fuehler: kein Fehler");
  pruefe(!p.zuordnungNoetig, "ein Fuehler: keine Zuordnung noetig");

  // Ein Fuehler, am Display als Vorzelt zugeordnet: Aussen bleibt frei.
  p = ds18::verteile(bus, 1, NIX, A);
  pruefe(p.vorzelt == 0 && p.aussen == ds18::KEINER, "ein Fuehler als Vorzelt: Aussen frei");
  pruefe(!p.aussenFehlt && !p.vorzeltFehlt && !p.zuordnungNoetig, "ein Fuehler als Vorzelt: kein Fehler");

  // Ein Fuehler, als Aussen zugeordnet.
  p = ds18::verteile(bus, 1, A, NIX);
  pruefe(p.aussen == 0 && p.vorzelt == ds18::KEINER && !p.aussenFehlt && !p.zuordnungNoetig, "ein Fuehler als Aussen");

  // Zwei Fuehler, nichts zugeordnet: Busreihenfolge, aber Zuordnung verlangt.
  memcpy(bus[1], B, 8);
  p = ds18::verteile(bus, 2, NIX, NIX);
  pruefe(p.aussen == 0 && p.vorzelt == 1, "zwei Fuehler: Busreihenfolge");
  pruefe(p.zuordnungNoetig, "zwei Fuehler ohne Zuordnung: Zuordnung noetig");

  // Zwei Fuehler, beide zugeordnet, auch in anderer Reihenfolge als am Bus.
  p = ds18::verteile(bus, 2, B, A);
  pruefe(p.aussen == 1 && p.vorzelt == 0, "zugeordnet gilt vor der Busreihenfolge");
  pruefe(!p.aussenFehlt && !p.vorzeltFehlt && !p.zuordnungNoetig, "beide zugeordnet: alles in Ordnung");

  // Nur Aussen zugeordnet (B): Vorzelt bekommt den uebrigen (A), nicht denselben Fuehler.
  p = ds18::verteile(bus, 2, B, NIX);
  pruefe(p.aussen == 1 && p.vorzelt == 0, "Aussen zugeordnet: Vorzelt bekommt den anderen");

  // Nur Vorzelt zugeordnet (A): Aussen bekommt den uebrigen (B).
  p = ds18::verteile(bus, 2, NIX, A);
  pruefe(p.vorzelt == 0 && p.aussen == 1, "Vorzelt zugeordnet: Aussen bekommt den anderen");

  // Zugeordneter Fuehler fehlt am Bus (Kabel ab): das ist ein Fehler.
  p = ds18::verteile(bus, 1, C, NIX);
  pruefe(p.aussenFehlt && p.aussen == ds18::KEINER, "zugeordneter Aussenfuehler fehlt");
  p = ds18::verteile(bus, 1, A, B);
  pruefe(!p.aussenFehlt && p.vorzeltFehlt && p.vorzelt == ds18::KEINER, "zugeordneter Vorzeltfuehler fehlt, Aussen laeuft");

  // Kein Fuehler am Bus.
  p = ds18::verteile(bus, 0, NIX, NIX);
  pruefe(p.aussen == ds18::KEINER && p.vorzelt == ds18::KEINER && !p.zuordnungNoetig, "kein Fuehler");

  // Drei Fuehler: Zuordnung noetig; kein Fuehler wird doppelt vergeben.
  memcpy(bus[2], C, 8);
  p = ds18::verteile(bus, 3, NIX, NIX);
  pruefe(p.aussen != p.vorzelt && p.zuordnungNoetig, "drei Fuehler: verschieden, Zuordnung noetig");

  if (fehler) { printf("%d Fehler\n", fehler); return 1; }
  printf("OK\n");
  return 0;
}
