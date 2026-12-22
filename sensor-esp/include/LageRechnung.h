#pragma once
#include <math.h>

// Reine Lagemathematik der Wasserwaage, ohne Arduino-Abhaengigkeit, damit sie
// auf dem Rechner nachgerechnet werden kann (tests/host/test_lagerechnung.cpp).
//
// Vorzeichen wie bisher im laufenden Stand (I2cSensors.cpp):
//   nick > 0 : Schwerkraft kippt nach VORN (Komponente entlang vorn positiv)
//   roll > 0 : Schwerkraft kippt nach RECHTS
// Die Achsen sind Einheitsvektoren im Sensorsystem; rechts = vorn x oben.
//
// Zwei Fehler der alten Rechnung, die hier behoben sind:
//  1. Roll war asin(g.rechts). Im Fahrzeugsystem ist g.rechts aber
//     cos(nick)*sin(roll): der Rollwert schrumpfte mit dem Nickwinkel. Mit
//     atan2 gegen die Hochkomponente kuerzt sich cos(nick) exakt heraus.
//     (Nick bleibt exakt, weil g.vorn nur vom Nick abhaengt.)
//  2. Der Nullpunkt wurde als WINKEL abgezogen. Winkel um zwei Achsen lassen
//     sich nicht einfach subtrahieren, sobald beide nicht klein sind. Der
//     Nullpunkt ist deshalb eine neue Bezugslage: die Senkrechte wird aus der
//     Schwerkraft neu gesetzt, die Laengsrichtung bleibt erhalten.
namespace lagerechnung {

constexpr float kGrad = 57.295779513082320876F;   // 180/pi

inline float punkt(const float a[3], const float b[3]) {
  return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}

inline bool normieren(float v[3]) {
  const float b = sqrtf(punkt(v, v));
  if (!isfinite(b) || b < 1e-4F) return false;
  v[0] /= b; v[1] /= b; v[2] /= b;
  return true;
}

// Nick und Roll in Grad aus dem Schwerkraftvektor (Laenge beliebig, > 0).
inline bool winkel(const float gIn[3], const float vorn[3], const float rechts[3],
                   const float oben[3], float& rollGrad, float& nickGrad) {
  float g[3] = {gIn[0], gIn[1], gIn[2]};
  if (!normieren(g)) return false;
  const float vorne = punkt(g, vorn);
  const float seit  = punkt(g, rechts);
  const float hoch  = punkt(g, oben);          // waagerecht: -1
  nickGrad = atan2f(vorne, sqrtf(seit*seit + hoch*hoch)) * kGrad;
  rollGrad = atan2f(seit, -hoch) * kGrad;
  return isfinite(nickGrad) && isfinite(rollGrad);
}

// Aus der Senkrechten und einer UNGEFAEHREN Laengsrichtung ein sauberes
// Rechtssystem bauen (Gram-Schmidt). oben wird normiert, vorn senkrecht dazu
// gestellt, rechts = vorn x oben. false, wenn vorn und oben zusammenfallen.
inline bool dreibein(float oben[3], float vorn[3], float rechts[3]) {
  if (!normieren(oben)) return false;
  const float s = punkt(vorn, oben);
  for (int i = 0; i < 3; ++i) vorn[i] -= s * oben[i];
  if (!normieren(vorn)) return false;
  rechts[0] = vorn[1]*oben[2] - vorn[2]*oben[1];
  rechts[1] = vorn[2]*oben[0] - vorn[0]*oben[2];
  rechts[2] = vorn[0]*oben[1] - vorn[1]*oben[0];
  return normieren(rechts);
}

// Nullpunkt: aktuelle Schwerkraft g wird zur neuen Senkrechten (oben = -g).
// vornIn ist die eingelernte (oder vorgegebene) Laengsrichtung.
inline bool nullpunkt(const float g[3], const float vornIn[3],
                      float oben[3], float vorn[3], float rechts[3]) {
  oben[0] = -g[0]; oben[1] = -g[1]; oben[2] = -g[2];
  vorn[0] = vornIn[0]; vorn[1] = vornIn[1]; vorn[2] = vornIn[2];
  return dreibein(oben, vorn, rechts);
}

}  // namespace lagerechnung
