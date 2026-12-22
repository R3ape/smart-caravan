// Prueft die Kopplungsregel des Sensors (PairingPolicy.h).
#include <cstdio>
#include <cstdint>
#include "PairingPolicy.h"

static int fehler = 0;
static void pruefe(bool ok, const char* was) {
  if (!ok) { ++fehler; printf("  FEHLER: %s\n", was); }
}

int main() {
  using namespace pairing;

  // 1. Noch nichts gekoppelt: jeder darf koppeln, auch ohne Fenster.
  pruefe(allowConnection(0, false, false), "ohne Bindung darf jedes Geraet koppeln");

  // 2. Schon gekoppelt: nur das bekannte Display, ausser das Fenster ist offen.
  pruefe(allowConnection(1, true, false), "bekanntes Display wird angenommen");
  pruefe(!allowConnection(1, false, false), "fremdes Geraet wird abgewiesen");
  pruefe(allowConnection(1, false, true), "fremdes Geraet darf bei offenem Fenster koppeln");
  pruefe(!allowConnection(3, false, false), "auch bei mehreren Bindungen: fremd abgewiesen");

  // 3. Fenster: offen fuer genau kWindowMs, dann zu.
  uint32_t bis = openWindow(1000);
  pruefe(windowOpen(1000, bis), "Fenster direkt nach dem Druck offen");
  pruefe(windowOpen(1000 + kWindowMs - 1, bis), "Fenster kurz vor Ablauf offen");
  pruefe(!windowOpen(1000 + kWindowMs, bis), "Fenster nach Ablauf zu");
  pruefe(!windowOpen(5000, 0), "0 bedeutet zu");

  // 4. Ueberlauf der Millisekunden (alle ~49 Tage) darf nichts verfaelschen.
  const uint32_t nahe = 0xFFFFFFFFu - 1000u;
  bis = openWindow(nahe);
  pruefe(windowOpen(nahe, bis), "Fenster offen kurz vor dem Ueberlauf");
  pruefe(windowOpen(nahe + 2000u, bis), "Fenster offen ueber den Ueberlauf hinweg");
  pruefe(!windowOpen(nahe + kWindowMs + 5u, bis), "Fenster nach dem Ueberlauf abgelaufen");
  pruefe(openWindow(0xFFFFFFFFu - kWindowMs + 1u) != 0, "openWindow liefert nie 0");

  // 5. Taster: ein Druck = ein Ereignis, Prellen zaehlt nicht, Halten loest nicht erneut aus.
  Button b;
  pruefe(!b.update(false, 0), "losgelassen: kein Ereignis");
  pruefe(!b.update(true, 100), "gerade gedrueckt: noch entprellen");
  pruefe(!b.update(false, 110), "Prellen: kein Ereignis");
  pruefe(!b.update(true, 120), "wieder gedrueckt: entprellen");
  pruefe(b.update(true, 170), "stabil gedrueckt: genau ein Ereignis");
  pruefe(!b.update(true, 400), "gehalten: kein zweites Ereignis");
  pruefe(!b.update(false, 500), "losgelassen: kein Ereignis");
  pruefe(!b.update(false, 600), "weiter losgelassen: kein Ereignis");
  pruefe(!b.update(true, 700), "neuer Druck: entprellen");
  pruefe(b.update(true, 760), "neuer Druck: wieder ein Ereignis");

  if (fehler) { printf("%d Fehler\n", fehler); return 1; }
  printf("alle Pruefungen bestanden\n");
  return 0;
}
