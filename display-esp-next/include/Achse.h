#pragma once
// Werteachse des Verlaufsdiagramms: vier gleich grosse, runde Schritte (fuenf Striche).
// Gerechnet wird in ganzen Diagrammeinheiten (bei Temperatur und Druck Zehntel).
#include <math.h>
#include <stdint.h>

namespace achse {

constexpr int kSchritte = 4;

struct Achse {
  int32_t unten = 0, schritt = 1;
  int32_t oben() const { return unten + kSchritte * schritt; }
};

// Naechster runder Schritt: 1, 2, 5, 10, 20, 50, ...
inline int32_t rund(double x) {
  static const int kStufen[3] = {1, 2, 5};
  double zehn = 1;
  while (true) {
    for (int f : kStufen)
      if (f * zehn >= x) return static_cast<int32_t>(f * zehn);
    zehn *= 10;
  }
}

// mn/mx: kleinster und groesster Wert; minSchritt: feinster sinnvoller Schritt;
// boden/decke: Grenzen, die die Achse nicht verlassen soll (z. B. 0 und 100 %).
inline Achse berechne(float mn, float mx, int32_t minSchritt, float boden = -INFINITY, float decke = INFINITY) {
  Achse a;
  double roh = (static_cast<double>(mx) - mn) / kSchritte;
  a.schritt = rund(roh > minSchritt ? roh : minSchritt);
  while (true) {
    const double s = a.schritt;
    double u = floor(mn / s) * s;
    // fast unveraenderte Werte in die Mitte ruecken statt auf den Rand
    if (mx - mn < s) u -= s;
    while (u + kSchritte * s > decke && u - s >= boden) u -= s;
    if (u < boden) u = ceil(boden / s) * s;
    if (u <= mn && u + kSchritte * s >= mx) { a.unten = static_cast<int32_t>(u); return a; }
    a.schritt = rund(s + 1);
  }
}

}  // namespace achse
