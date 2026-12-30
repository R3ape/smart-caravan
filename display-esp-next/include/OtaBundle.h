#pragma once
// Sammelpaket fuer das Funkupdate: eine Datei mit dem Sensor- UND dem Display-Paket.
//
// Aufbau: Kopf (12 Byte) | vollstaendiges Sensor-Paket (.scu) | vollstaendiges Display-Paket (.scu)
// Jedes Teilpaket behaelt Kopf, Signatur und Pruefsumme. Das Sammelpaket selbst braucht keine
// Signatur: Wer es faelscht, kann nur beliebig echte Teilpakete zusammenstellen, nie ein
// unsigniertes Image einschleusen. Die Reihenfolge ist fest - erst der Sensor, dann das Display.

#include <stdint.h>
#include <string.h>

#pragma pack(push, 1)
struct OtaBundleHeader {
  char magic[4];          // SCB1
  uint32_t sensorBytes;   // Laenge des Sensor-Pakets samt Kopf, little endian
  uint32_t displayBytes;  // Laenge des Display-Pakets samt Kopf
};
#pragma pack(pop)

static_assert(sizeof(OtaBundleHeader) == 12, "OTA-Sammelpaketkopf");

inline bool otaIsBundle(const char first4[4]) { return memcmp(first4, "SCB1", 4) == 0; }

// Stimmen Laengen und Dateigroesse? kopf: Laenge eines Teilpaketkopfs (OtaHeader, 300 Byte).
// Die Pruefung der Signaturen geschieht danach je Teilpaket.
inline bool otaBundleSizesValid(const OtaBundleHeader& h, uint64_t fileSize, uint32_t kopf,
                                uint32_t sensorMax, uint32_t displayMax) {
  if (!otaIsBundle(h.magic)) return false;
  if (h.sensorBytes < kopf + 1024u || h.sensorBytes > kopf + sensorMax) return false;
  if (h.displayBytes < kopf + 1024u || h.displayBytes > kopf + displayMax) return false;
  return sizeof(OtaBundleHeader) + static_cast<uint64_t>(h.sensorBytes) + h.displayBytes == fileSize;
}
