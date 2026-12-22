// Prueft die Drehrechnung fuer Hochkant: Punkte, Bereiche, Touch und Pixelkopie.
#include <cstdio>
#include <vector>
#include <cstdint>
#include "Drehung.h"

using namespace drehung;

static int fehler = 0;
static void pruefe(bool ok, const char* was) {
  if (!ok) { ++fehler; printf("  FEHLER: %s\n", was); }
}

int main() {
  // 1. Abmessungen
  pruefe(logischB(0) == 1024 && logischH(0) == 600, "quer 1024x600");
  pruefe(logischB(1) == 600 && logischH(1) == 1024, "hochkant 600x1024");
  pruefe(logischB(2) == 1024 && logischH(2) == 600, "180 Grad 1024x600");
  pruefe(logischB(3) == 600 && logischH(3) == 1024, "270 Grad 600x1024");
  pruefe(normal(7) == 0 && normal(-1) == 0 && normal(3) == 3, "ungueltige Werte -> quer");

  // 2. Jede logische Ecke und Mitte landet im Panel, und der Touch dreht zurueck
  for (int o = 0; o < 4; ++o) {
    const int B = logischB(o), H = logischH(o);
    int treffer = 0;
    std::vector<char> belegt(static_cast<size_t>(kPanelB) * kPanelH, 0);
    for (int ly = 0; ly < H; ++ly) {
      for (int lx = 0; lx < B; ++lx) {
        int px, py, bx, by;
        zuPanel(o, lx, ly, px, py);
        if (px < 0 || px >= kPanelB || py < 0 || py >= kPanelH) { pruefe(false, "Punkt ausserhalb des Panels"); goto weiter; }
        zuLogisch(o, px, py, bx, by);
        if (bx != lx || by != ly) { pruefe(false, "Touch dreht nicht zurueck"); goto weiter; }
        belegt[static_cast<size_t>(py) * kPanelB + px]++;
        ++treffer;
      }
    }
    pruefe(treffer == kPanelB * kPanelH, "alle Pixel abgedeckt");
    for (char c : belegt) if (c != 1) { pruefe(false, "jedes Panelpixel genau einmal"); break; }
  weiter:;
  }

  // 3. Orientierung: logisch "oben links" (0,0) liegt bei 90 Grad im Panel rechts oben,
  //    bei 270 Grad links unten (Bild im Uhrzeigersinn bzw. dagegen gedreht).
  { int px, py;
    zuPanel(1, 0, 0, px, py); pruefe(px == 0 && py == kPanelH - 1, "90 Grad: oben links -> Panel links unten");
    zuPanel(1, 599, 0, px, py); pruefe(px == 0 && py == 0, "90 Grad: oben rechts -> Panel links oben");
    zuPanel(1, 0, 1023, px, py); pruefe(px == 1023 && py == kPanelH - 1, "90 Grad: unten links -> Panel rechts unten");
    zuPanel(3, 0, 0, px, py); pruefe(px == 1023 && py == 0, "270 Grad: oben links -> Panel rechts oben");
    zuPanel(3, 599, 1023, px, py); pruefe(px == 0 && py == 599, "270 Grad: unten rechts -> Panel links unten"); }

  // 4. Bereiche: das gedrehte Rechteck enthaelt genau die gedrehten Eckpunkte
  { const Bereich a{10, 20, 109, 59};   // 100 x 40 logisch
    for (int o = 0; o < 4; ++o) {
      const Bereich r = zuPanel(o, a);
      const int b = r.x2 - r.x1 + 1, h = r.y2 - r.y1 + 1;
      if (hochkant(o)) pruefe(b == 40 && h == 100, "Bereich: Breite/Hoehe getauscht");
      else pruefe(b == 100 && h == 40, "Bereich: Breite/Hoehe gleich");
      pruefe(r.x1 >= 0 && r.y1 >= 0 && r.x2 < kPanelB && r.y2 < kPanelH, "Bereich im Panel");
    } }

  // 5. Pixelkopie: jedes Pixel im Bereich landet dort, wo zuPanel es hinrechnet;
  //    ausserhalb des Bereichs bleibt das Ziel unberuehrt
  for (int o = 0; o < 4; ++o) {
    const int B = logischB(o), H = logischH(o);
    std::vector<uint16_t> quelle(static_cast<size_t>(B) * H);
    for (int y = 0; y < H; ++y) for (int x = 0; x < B; ++x)
      quelle[static_cast<size_t>(y) * B + x] = static_cast<uint16_t>((x * 7 + y * 13 + 1) & 0xFFFF);
    std::vector<uint16_t> ziel(static_cast<size_t>(kPanelB) * kPanelH, 0xABCD);
    const Bereich a{5, 7, B - 6, H - 9};   // nicht kachelbuendig
    drehe(o, quelle.data(), ziel.data(), a);
    int falsch = 0, fremd = 0;
    for (int y = 0; y < H; ++y) for (int x = 0; x < B; ++x) {
      int px, py; zuPanel(o, x, y, px, py);
      const bool drin = x >= a.x1 && x <= a.x2 && y >= a.y1 && y <= a.y2;
      const uint16_t ist = ziel[static_cast<size_t>(py) * kPanelB + px];
      if (drin && ist != quelle[static_cast<size_t>(y) * B + x]) ++falsch;
      if (!drin && ist != 0xABCD) ++fremd;
    }
    pruefe(falsch == 0, "Pixelkopie: alle Pixel am richtigen Platz");
    pruefe(fremd == 0, "Pixelkopie: nichts ausserhalb des Bereichs veraendert");
  }

  // 6. Eine Kachelkante (16 Pixel) und ein einzelnes Pixel
  { const int o = 1; const int B = logischB(o), H = logischH(o);
    std::vector<uint16_t> q(static_cast<size_t>(B) * H, 0);
    std::vector<uint16_t> z(static_cast<size_t>(kPanelB) * kPanelH, 0);
    q[static_cast<size_t>(16) * B + 16] = 0x1234;
    drehe(o, q.data(), z.data(), Bereich{16, 16, 16, 16});
    int px, py; zuPanel(o, 16, 16, px, py);
    pruefe(z[static_cast<size_t>(py) * kPanelB + px] == 0x1234, "einzelnes Pixel an der Kachelkante"); }

  printf("test_drehung: %s\n", fehler ? "FEHLER" : "alles in Ordnung");
  return fehler ? 1 : 0;
}
