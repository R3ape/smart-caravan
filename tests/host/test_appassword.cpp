// Prueft den Erzeuger des Access-Point-Passworts: Laenge, Zeichensatz, Verhalten bei
// zu kleinem Puffer, Wiederholbarkeit bei gleicher Eingabe und Verschiedenheit bei
// verschiedener Eingabe, dazu eine Stichprobe mit einem Zufallsgenerator.
#include <cstdio>
#include <cstring>
#include <random>
#include <set>
#include <string>
#include "ApPassword.h"

static int fehler = 0;
static void pruefe(bool ok, const char* was) {
  if (!ok) { ++fehler; printf("  FEHLER: %s\n", was); }
}

int main() {
  using namespace appassword;
  static_assert(sizeof(ALPHABET) - 1 == 32, "Alphabet muss 32 Zeichen haben");

  // Zeichensatz: keine Verwechslungsgefahr, keine Doppelten
  std::set<char> alle(ALPHABET, ALPHABET + 32);
  pruefe(alle.size() == 32, "Alphabet ohne Doppelte");
  for (char c : std::string("01OolI"))
    pruefe(alle.count(c) == 0, "verwechselbares Zeichen im Alphabet");
  for (char c : alle) pruefe((c >= '2' && c <= '9') || (c >= 'a' && c <= 'z'), "nur Kleinbuchstaben und Ziffern");

  // Laenge und Zeichensatz, auch bei Extremwerten
  const uint32_t extrem[][2] = {{0, 0}, {0xFFFFFFFFu, 0xFFFFFFFFu}, {0x12345678u, 0x9ABCDEF0u}};
  for (auto& w : extrem) {
    char pw[LENGTH + 1];
    pruefe(fromWords(w, 2, pw, sizeof(pw)), "Erzeugung gelingt");
    pruefe(strlen(pw) == LENGTH, "Laenge 10");
    pruefe(LENGTH >= 8 && LENGTH <= 63, "WPA2-tauglich");
    for (size_t i = 0; i < LENGTH; ++i) pruefe(alle.count(pw[i]) == 1, "Zeichen aus dem Alphabet");
  }

  // Gleiche Eingabe, gleiches Passwort; verschiedene Eingabe, verschiedenes Passwort
  char a[LENGTH + 1], b[LENGTH + 1];
  const uint32_t w1[2] = {1, 2}, w2[2] = {1, 3}, w3[2] = {2, 2};
  fromWords(w1, 2, a, sizeof(a)); fromWords(w1, 2, b, sizeof(b));
  pruefe(strcmp(a, b) == 0, "gleiche Eingabe = gleiches Passwort");
  fromWords(w2, 2, b, sizeof(b));
  pruefe(strcmp(a, b) != 0, "anderes zweites Wort = anderes Passwort");
  fromWords(w3, 2, b, sizeof(b));
  pruefe(strcmp(a, b) != 0, "anderes erstes Wort = anderes Passwort");

  // Jedes Bit der 50 genutzten Bit wirkt: ein einzelnes gekipptes Bit aendert das Passwort
  for (int wort = 0; wort < 2; ++wort)
    for (int bit = 0; bit < (wort == 0 ? 30 : 20); ++bit) {
      uint32_t x[2] = {0xA5A5A5A5u, 0x5A5A5A5Au}, y[2] = {x[0], x[1]};
      y[wort] ^= (1u << bit);
      char p[LENGTH + 1], q[LENGTH + 1];
      fromWords(x, 2, p, sizeof(p)); fromWords(y, 2, q, sizeof(q));
      pruefe(strcmp(p, q) != 0, "gekipptes Bit aendert das Passwort");
    }

  // Ablehnung bei zu wenig Platz oder Eingabe; Ausgabe bleibt leer
  char klein[LENGTH];
  memset(klein, 'x', sizeof(klein));
  pruefe(!fromWords(w1, 2, klein, sizeof(klein)) && klein[0] == 0, "zu kleiner Puffer");
  char p[LENGTH + 1];
  pruefe(!fromWords(w1, 1, p, sizeof(p)) && p[0] == 0, "zu wenig Woerter");
  pruefe(!fromWords(nullptr, 2, p, sizeof(p)), "kein Eingabefeld");
  pruefe(!fromWords(w1, 2, nullptr, 0), "kein Ausgabefeld");

  // Stichprobe mit Zufallsgenerator: 20000 Passwoerter, keine Wiederholung
  std::mt19937 gen(12345);
  std::set<std::string> gesehen;
  int zaehler[32] = {0};
  for (int i = 0; i < 20000; ++i) {
    char pw[LENGTH + 1];
    pruefe(generate([&] { return gen(); }, pw, sizeof(pw)), "generate");
    pruefe(strlen(pw) == LENGTH, "Laenge bei Stichprobe");
    gesehen.insert(pw);
    for (size_t k = 0; k < LENGTH; ++k) zaehler[strchr(ALPHABET, pw[k]) - ALPHABET]++;
  }
  pruefe(gesehen.size() == 20000, "keine Wiederholung in 20000 Passwoertern");
  // Gleichverteilung grob: erwartet 6250 je Zeichen, erlaubt +-10 %
  for (int k = 0; k < 32; ++k)
    pruefe(zaehler[k] > 5600 && zaehler[k] < 6900, "Zeichen etwa gleich haeufig");

  if (fehler) { printf("%d Fehler\n", fehler); return 1; }
  printf("ok\n");
  return 0;
}
