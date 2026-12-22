#pragma once
// Zufaelliges WLAN-Passwort fuer den Access Point, ohne Arduino und ohne Hardware.
//
// Jedes Geraet erzeugt beim allerersten Start sein eigenes Passwort, damit nicht
// alle ausgelieferten Cockpits dasselbe Standardpasswort tragen. Die Zufallsquelle
// (im Geraet esp_random()) kommt von aussen, damit die Funktion am Rechner testbar ist.
//
// Zeichensatz: 32 Zeichen, also genau 5 Bit je Zeichen, nur Kleinbuchstaben und
// Ziffern, ohne die leicht zu verwechselnden 0 O o 1 l I. Kleinbuchstaben, weil die
// Bildschirmtastatur im Kleinbuchstabenmodus startet. Zehn Zeichen = 50 Bit.
#include <cstddef>
#include <cstdint>

namespace appassword {

constexpr size_t LENGTH = 10;                       // Zeichen ohne Abschluss
constexpr size_t WORDS_NEEDED = 2;                  // 6 Zeichen je 32-Bit-Wort
constexpr char ALPHABET[] = "23456789abcdefghijkmnpqrstuvwxyz";   // 32 Zeichen

// Fuellt out mit LENGTH Zeichen plus Abschluss (outSize >= LENGTH + 1) aus words.
// Gibt false zurueck, wenn zu wenig Woerter oder zu wenig Platz da sind; out ist
// dann leer. Gleiche Woerter ergeben immer dasselbe Passwort.
inline bool fromWords(const uint32_t* words, size_t wordCount, char* out, size_t outSize) {
  if (!out || outSize == 0) return false;
  out[0] = 0;
  if (!words || wordCount < WORDS_NEEDED || outSize < LENGTH + 1) return false;
  for (size_t i = 0; i < LENGTH; ++i)
    out[i] = ALPHABET[(words[i / 6] >> (5 * (i % 6))) & 31u];
  out[LENGTH] = 0;
  return true;
}

// Bequemer Aufruf mit einer Zufallsquelle (im Geraet: esp_random).
template <typename Rng>
inline bool generate(Rng rng, char* out, size_t outSize) {
  const uint32_t w[WORDS_NEEDED] = {static_cast<uint32_t>(rng()), static_cast<uint32_t>(rng())};
  return fromWords(w, WORDS_NEEDED, out, outSize);
}

}  // namespace appassword
