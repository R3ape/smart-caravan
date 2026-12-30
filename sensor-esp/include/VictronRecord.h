#pragma once

#include <stddef.h>
#include <stdint.h>

// Prueft den Herstellerdatensatz eines Victron-Rundrufs (ohne die zwei Bytes der
// Firmenkennung 0x02E1) auf "Instant Readout eines Solarreglers".
//
//   [0] 0x10 Produkt-Rundruf   [1] Laenge/Art   [2..3] Produktkennung (LE)
//   [4] Datensatzart: 0x01 = Solarregler       [5..6] Nonce   [7] 1. Schluesselbyte
//
// Frueher verlangte der Code zusaetzlich, dass das hohe Byte der Produktkennung 0xA0
// ist. Das lies nur die MPPT-Familie A0xx durch; Geraete mit anderer Kennung (etwa ein
// Bluetooth-Dongle, der sich mit seiner eigenen Kennung meldet) wurden stillschweigend
// verworfen. Massgeblich ist die Datensatzart.
inline bool victronIsSolarRecord(const uint8_t* bytes, size_t length) {
  return length >= 20 && bytes[0] == 0x10 && bytes[4] == 0x01;
}
