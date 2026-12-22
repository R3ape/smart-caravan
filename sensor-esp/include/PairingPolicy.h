#pragma once
// Kopplungsregel des Sensors (ohne Arduino-Abhaengigkeit, damit sie am Rechner
// getestet werden kann; tests/host/test_pairing.cpp).
//
// Der Sensor nimmt ein NEUES Display nur an, wenn
//  - noch kein Geraet gekoppelt ist, oder
//  - das Kopplungsfenster offen ist (BOOT-Taste, fuenf Minuten).
// Ein bereits gekoppeltes Display darf jederzeit verbinden.
#include <stdint.h>

namespace pairing {

constexpr uint32_t kWindowMs = 5UL * 60UL * 1000UL;

// Zeitpunkt, bis zu dem das Fenster offen ist (0 = zu). Rechnet mit
// Ueberlauf der Millisekunden (alle ~49 Tage) richtig.
inline uint32_t openWindow(uint32_t now) {
  const uint32_t bis = now + kWindowMs;
  return bis ? bis : 1;
}

inline bool windowOpen(uint32_t now, uint32_t bis) {
  return bis != 0 && static_cast<int32_t>(bis - now) > 0;
}

inline bool allowConnection(int numBonds, bool peerBonded, bool window) {
  return numBonds <= 0 || peerBonded || window;
}

// Entprellter Taster (aktiv = gedrueckt). update() liefert true genau
// einmal je Druck, nicht solange er gehalten wird.
struct Button {
  uint32_t lastChange = 0;
  bool lastRaw = false;
  bool stable = false;
  bool update(bool pressedRaw, uint32_t now, uint32_t debounceMs = 40) {
    if (pressedRaw != lastRaw) { lastRaw = pressedRaw; lastChange = now; }
    if (now - lastChange >= debounceMs && pressedRaw != stable) {
      stable = pressedRaw;
      return stable;
    }
    return false;
  }
};

}  // namespace pairing
