// Regeln der Klima-Automatik (display-esp-next/include/KlimaAuto.h).
#include <cstdio>
#include "KlimaAuto.h"
using namespace klima;

static int fehler = 0;
#define PRUEFE(x) do { if (!(x)) { printf("  Zeile %d: %s\n", __LINE__, #x); ++fehler; } } while (0)

static Eingang ein(float innen, int stunde = 14, float aussen = 28) {
  Eingang e; e.innen = innen; e.stunde = stunde; e.aussen = aussen; e.belegt = 0x7F; return e;
}

int main() {
  Einstellung s;   // 23 Grad, nachts Stufe 2, tags Stufe 3
  { Zustand z; PRUEFE(entscheide(s, ein(27), z, 1) == Befehl::Kuehlen3); }
  { Zustand z; PRUEFE(entscheide(s, ein(29), z, 1) == Befehl::Kuehlen3); }       // Tagesdeckel
  { Zustand z; PRUEFE(entscheide(s, ein(29, 23), z, 1) == Befehl::Kuehlen2); }   // nachts leiser
  { Zustand z; PRUEFE(entscheide(s, ein(23.8F), z, 1) == Befehl::Kuehlen1); }
  {  // Ziel erreicht: Kompressor erst nach Mindestlaufzeit aus, tags lueften, nachts aus
    Zustand z;
    entscheide(s, ein(25), z, 1);
    PRUEFE(entscheide(s, ein(22.4F), z, 60) != Befehl::Lueften);
    PRUEFE(entscheide(s, ein(22.4F), z, 600) == Befehl::Lueften);
    PRUEFE(entscheide(s, ein(22.4F, 2), z, 1) == Befehl::Aus);
    PRUEFE(entscheide(s, ein(23.8F), z, 60) == Befehl::Lueften);   // Wiederanlauf wartet
    PRUEFE(entscheide(s, ein(23.8F), z, 600) == Befehl::Kuehlen1);
  }
  {  // Nachtbeginn senkt die Stufe sofort
    Zustand z; entscheide(s, ein(27, 21), z, 1);
    PRUEFE(entscheide(s, ein(27, 22), z, 10) == Befehl::Kuehlen2);
  }
  {  // draussen kuehl: kein Kuehlen
    Zustand z; PRUEFE(entscheide(s, ein(26, 14, 12), z, 1) == Befehl::Lueften);
  }
  {  // Heizen nur, wenn vorhanden
    Zustand z; PRUEFE(entscheide(s, ein(18), z, 1) == Befehl::Lueften);
    Einstellung h = s; h.heizen = true; Zustand y;
    PRUEFE(entscheide(h, ein(18, 14, 5), y, 1) == Befehl::Heizen);
  }
  {  // nur eine Stufe angelernt
    Zustand z; Eingang e = ein(27); e.belegt = (1 << 0) | (1 << 2);
    PRUEFE(entscheide(s, e, z, 1) == Befehl::Kuehlen2);
  }
  { Zustand z; Eingang e = ein(27); e.innen = NAN; PRUEFE(entscheide(s, e, z, 1) == Befehl::Nichts); }
  PRUEFE(istNacht(s, 23) && istNacht(s, 6) && !istNacht(s, 7) && !istNacht(s, -1));
  PRUEFE(empfehlung(34, 20) == 27 && empfehlung(34, 27) == 0 && empfehlung(25, 20) == 0);
  if (fehler) { printf("%d Fehler\n", fehler); return 1; }
  return 0;
}
