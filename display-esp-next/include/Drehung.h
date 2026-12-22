#pragma once
#include <stdint.h>
#include <stddef.h>

// Drehung der Anzeige (Quer / Hochkant) - reine Rechnung ohne LVGL/Arduino
// (Hosttest: tests/host/test_drehung.cpp).
//
// Das Panel ist fest 1024x600. Bei Hochkant rendert LVGL in einen logischen
// Puffer 600x1024; beim Ausgeben wird er gedreht in den Panel-Puffer kopiert.
//
// Ausrichtung:
//   0 = Quer (wie bisher, keine Drehung)
//   1 = Hochkant, Bild im Uhrzeigersinn um 90 Grad gedreht
//       (logisch oben = physisch rechts)
//   2 = Quer, 180 Grad gedreht
//   3 = Hochkant, Bild um 270 Grad gedreht
//       (logisch oben = physisch links)
namespace drehung {

constexpr int kPanelB = 1024;
constexpr int kPanelH = 600;

inline bool gueltig(int o) { return o >= 0 && o <= 3; }
inline int normal(int o) { return gueltig(o) ? o : 0; }
inline bool hochkant(int o) { return o == 1 || o == 3; }
inline int logischB(int o) { return hochkant(o) ? kPanelH : kPanelB; }
inline int logischH(int o) { return hochkant(o) ? kPanelB : kPanelH; }

struct Bereich { int x1, y1, x2, y2; };

// logisch -> physisch
inline void zuPanel(int o, int lx, int ly, int& px, int& py) {
  switch (o) {
    case 1: px = ly;                 py = kPanelH - 1 - lx; break;
    case 2: px = kPanelB - 1 - lx;   py = kPanelH - 1 - ly; break;
    case 3: px = kPanelB - 1 - ly;   py = lx;               break;
    default: px = lx;                py = ly;               break;
  }
}

// physisch -> logisch (Touch)
inline void zuLogisch(int o, int px, int py, int& lx, int& ly) {
  switch (o) {
    case 1: lx = kPanelH - 1 - py;   ly = px;               break;
    case 2: lx = kPanelB - 1 - px;   ly = kPanelH - 1 - py; break;
    case 3: lx = py;                 ly = kPanelB - 1 - px; break;
    default: lx = px;                ly = py;               break;
  }
}

// Rechteck (logisch) -> umschliessendes Rechteck im Panel
inline Bereich zuPanel(int o, const Bereich& a) {
  int ax, ay, bx, by;
  zuPanel(o, a.x1, a.y1, ax, ay);
  zuPanel(o, a.x2, a.y2, bx, by);
  Bereich r;
  r.x1 = ax < bx ? ax : bx; r.x2 = ax < bx ? bx : ax;
  r.y1 = ay < by ? ay : by; r.y2 = ay < by ? by : ay;
  return r;
}

// Kopiert das logische Rechteck `a` aus `quelle` (Zeilenbreite logischB Pixel)
// gedreht in `ziel` (Zeilenbreite kPanelB Pixel). Nur RGB565.
// Kachelweise, damit der Zugriff auf den (langsamen) PSRAM cachefreundlich bleibt.
inline void drehe(int o, const uint16_t* quelle, uint16_t* ziel, const Bereich& a) {
  const int lb = logischB(o);
  constexpr int K = 16;
  for (int ky = a.y1; ky <= a.y2; ky += K) {
    const int ye = (ky + K - 1 < a.y2) ? ky + K - 1 : a.y2;
    for (int kx = a.x1; kx <= a.x2; kx += K) {
      const int xe = (kx + K - 1 < a.x2) ? kx + K - 1 : a.x2;
      for (int ly = ky; ly <= ye; ++ly) {
        const uint16_t* zeile = quelle + static_cast<size_t>(ly) * lb;
        for (int lx = kx; lx <= xe; ++lx) {
          int px, py;
          zuPanel(o, lx, ly, px, py);
          ziel[static_cast<size_t>(py) * kPanelB + px] = zeile[lx];
        }
      }
    }
  }
}

}  // namespace drehung
