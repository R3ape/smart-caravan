#include <cstdio>
#include <cmath>
#include "LageRechnung.h"

using namespace lagerechnung;

static int fehler = 0;
static void pruefe(bool ok, const char* was) {
  if (!ok) { ++fehler; printf("  FEHLER: %s\n", was); }
}
static bool nah(float a, float b, float tol = 0.02F) { return fabsf(a - b) <= tol; }

// Schwerkraft fuer ein Fahrzeug, das erst um Roll, dann um Nick gekippt ist,
// ausgedrueckt im Fahrzeugsystem (vorn, rechts, oben). Vorzeichen wie in
// LageRechnung.h: nick > 0 = Schwerkraft nach vorn, roll > 0 = nach rechts.
// Fahrzeugsystem: g = (sin n, cos n * sin r, -cos n * cos r).
static void schwerkraft(float nickGrad, float rollGrad, float g[3]) {
  const float n = nickGrad / kGrad, r = rollGrad / kGrad;
  g[0] = sinf(n);
  g[1] = cosf(n) * sinf(r);
  g[2] = -cosf(n) * cosf(r);
}

int main() {
  // Vorgaben: vorn = +X, oben = +Z, rechts = vorn x oben = (0,-1,0)
  const float vorn[3] = {1, 0, 0}, rechts[3] = {0, -1, 0}, oben[3] = {0, 0, 1};
  // Im Sensorsystem ist "rechts" = -Y; fuer die Pruefung die Schwerkraft daher
  // direkt aus den Achsen zusammensetzen.
  auto imSensor = [&](float nick, float roll, float g[3]) {
    float f[3]; schwerkraft(nick, roll, f);
    for (int i = 0; i < 3; ++i) g[i] = f[0]*vorn[i] + f[1]*rechts[i] + f[2]*oben[i];
  };

  float roll, nick, g[3];

  // 1. Waagerecht
  imSensor(0, 0, g);
  pruefe(winkel(g, vorn, rechts, oben, roll, nick), "waagerecht rechenbar");
  pruefe(nah(roll, 0) && nah(nick, 0), "waagerecht ergibt 0/0");

  // 2. Die Rechenfehler der alten Formel: Roll darf mit dem Nick NICHT schrumpfen.
  struct F { float n, r; } faelle[] = {{0, 5}, {5, 5}, {20, 5}, {45, 5}, {60, 10}, {-30, -8}, {10, 0}, {-25, 0}};
  for (auto f : faelle) {
    imSensor(f.n, f.r, g);
    winkel(g, vorn, rechts, oben, roll, nick);
    char text[96];
    snprintf(text, sizeof(text), "nick %.0f roll %.0f -> gemessen nick %.3f roll %.3f", f.n, f.r, nick, roll);
    pruefe(nah(nick, f.n) && nah(roll, f.r), text);
    // Zum Vergleich die ALTE Formel: asin(g.rechts) ist bei grossem Nick klar falsch.
    float gn[3] = {g[0], g[1], g[2]}; normieren(gn);
    const float alt = asinf(punkt(gn, rechts)) * kGrad;
    if (fabsf(f.n) >= 45 && fabsf(f.r) >= 5)
      pruefe(fabsf(alt - f.r) > 1.0F, "alte Formel weicht bei 45 Grad Nick sichtbar ab (Beleg des Fehlers)");
  }

  // 3. Laenge des Vektors egal
  imSensor(12, -7, g);
  for (int i = 0; i < 3; ++i) g[i] *= 9.81F;
  winkel(g, vorn, rechts, oben, roll, nick);
  pruefe(nah(nick, 12) && nah(roll, -7), "Laenge egal (m/s^2)");

  // 4. Ungueltige Eingaben
  const float null[3] = {0, 0, 0};
  pruefe(!winkel(null, vorn, rechts, oben, roll, nick), "Nullvektor abgelehnt");
  const float nan3[3] = {NAN, 0, 0};
  pruefe(!winkel(nan3, vorn, rechts, oben, roll, nick), "NaN abgelehnt");

  // 5. Nullpunkt: bei schiefem Stand setzen -> dort 0/0, danach wird jede
  //    ZUSAETZLICHE Drehung richtig gemessen (nicht nur bei kleinen Winkeln).
  imSensor(6, 4, g);
  float o2[3], v2[3], r2[3];
  pruefe(nullpunkt(g, vorn, o2, v2, r2), "Nullpunkt setzbar");
  winkel(g, v2, r2, o2, roll, nick);
  pruefe(nah(roll, 0, 0.001F) && nah(nick, 0, 0.001F), "am Nullpunkt 0/0");
  // Rechtssystem und Orthogonalitaet
  pruefe(nah(punkt(o2, v2), 0, 1e-4F) && nah(punkt(o2, r2), 0, 1e-4F) && nah(punkt(v2, r2), 0, 1e-4F), "Dreibein orthogonal");
  pruefe(nah(punkt(o2, o2), 1, 1e-4F) && nah(punkt(v2, v2), 1, 1e-4F) && nah(punkt(r2, r2), 1, 1e-4F), "Dreibein normiert");

  // Zusatzdrehung um die neue Laengsachse (reiner Roll um 3 Grad) und um die neue
  // Querachse (reiner Nick um 3 Grad), jeweils vom Nullpunkt aus.
  auto drehe = [&](const float achse[3], float grad, const float in[3], float out[3]) {
    // Rodrigues: Vektor um Einheitsachse drehen
    const float w = grad / kGrad, c = cosf(w), s = sinf(w);
    const float k[3] = {achse[1]*in[2]-achse[2]*in[1], achse[2]*in[0]-achse[0]*in[2], achse[0]*in[1]-achse[1]*in[0]};
    const float d = punkt(achse, in);
    for (int i = 0; i < 3; ++i) out[i] = in[i]*c + k[i]*s + achse[i]*d*(1 - c);
  };
  float gz[3];
  // Nick um die Querachse = Drehung um "rechts": Schwerkraft kippt nach vorn
  drehe(r2, -3.0F, g, gz);
  winkel(gz, v2, r2, o2, roll, nick);
  pruefe(nah(roll, 0, 0.02F) && nah(fabsf(nick), 3.0F, 0.02F), "3 Grad Nick vom Nullpunkt: Roll bleibt 0");
  drehe(v2, 3.0F, g, gz);
  winkel(gz, v2, r2, o2, roll, nick);
  pruefe(nah(nick, 0, 0.02F) && nah(fabsf(roll), 3.0F, 0.02F), "3 Grad Roll vom Nullpunkt: Nick bleibt 0");

  // 6. Altes Verfahren zum Vergleich: Winkel abziehen entkoppelt NICHT, wenn der
  //    Nullpunkt bei grossem Nick liegt.
  imSensor(40, 5, g);                       // Nullpunkt-Lage
  float n0, r0; winkel(g, vorn, rechts, oben, r0, n0);
  float g2[3]; imSensor(40, 8, g2);         // dort um 3 Grad Roll weitergedreht
  float n1, r1; winkel(g2, vorn, rechts, oben, r1, n1);
  pruefe(nah(r1 - r0, 3.0F, 0.05F), "Abziehen klappt hier nur, weil Roll um die Fahrzeugachse gedreht ist (Hinweis)");
  float oz[3], vz[3], rz[3];
  pruefe(nullpunkt(g, vorn, oz, vz, rz), "Nullpunkt bei 40 Grad Nick");
  float rn, nn; winkel(g2, vz, rz, oz, rn, nn);
  pruefe(nah(fabsf(rn), 3.0F * cosf(40.0F / kGrad), 0.3F) || nah(fabsf(rn), 3.0F, 0.3F), "Roll im neuen Bezug plausibel");
  pruefe(fabsf(nn) < 3.0F, "Nick im neuen Bezug klein");

  // 7. Laengsrichtung und Senkrechte fallen zusammen -> abgelehnt, nicht NaN
  const float senkrecht[3] = {0, 0, -1}, vornGleich[3] = {0, 0, 1};
  pruefe(!nullpunkt(senkrecht, vornGleich, o2, v2, r2), "Laengsrichtung parallel zur Senkrechten abgelehnt");

  printf("test_lagerechnung: %s\n", fehler ? "FEHLER" : "alles in Ordnung");
  return fehler ? 1 : 0;
}
