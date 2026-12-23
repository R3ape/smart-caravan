#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

// Senso4s (BLE-Gasflaschenwaage): Auswertung der Rundrufe, Konfigurations- und
// Nullabgleich-Telegramme. BEWUSST ohne Arduino- und NimBLE-Abhaengigkeit, damit
// sie auf dem Rechner nachgerechnet werden kann (tests/host/test_senso4s.cpp) -
// genau wie MopekaDecode.h.
//
// Quelle des Protokolls: das Projekt github.com/ksanislo/senso4s_ble (Apache-2.0,
// Home-Assistant-Integration, dort gegen das Herstellerprotokoll v1.0 gelesen).
// Der Code hier ist eine eigene Umsetzung; uebernommen sind nur die Tatsachen
// (Byte-Lagen, Kennungen, Wertebereiche). Dank an Ken Sanislo.
//
// Rundruf (alle 500 ms, die Bytes aendern sich nur nach einer Messung, die
// Messung laeuft einmal je 15 Minuten):
//   Hersteller-ID 0x09CC (aeltere Geraete 0x0059 = Nordic, mehrdeutig), danach
//   12 Nutzbytes. NimBLE liefert getManufacturerData() MIT der ID (little
//   endian), also 14 Byte; decode() erwartet genau diese 14.
//   Byte 0 (D1)  oberes Halbbyte: 0b1000 = BASIC, kleiner = PLUS mit den
//                Warnbits 4 Bewegung, 2 Neigung, 1 Temperatur;
//                unteres Halbbyte: Nutzungsmodus 1..5
//   Byte 1 (D2)  Fuellstand 0..100 %, oder 0xFF nicht bereit (Nullabgleich
//                fehlt), 0xFE Batterie leer, 0xFC Einrichtungsfehler,
//                0xF1..0xF7 Anlaufwarnungen (PLUS, Bits wie oben)
//   Byte 2,3     nicht ausgewertet
//   Byte 4 (D4)  Batterie in Prozent
//   Byte 5       nicht ausgewertet
//   Byte 6..11   MAC-Adresse (Byte-Reihenfolge laut Quelle UNGEKLAERT: vorwaerts
//                oder rueckwaerts, beide gelten)
// Mit der mehrdeutigen ID 0x0059 gilt ein Rundruf nur, wenn der Name "SENSO4S"
// lautet oder alle Felder stimmig sind UND die MAC im Paket zur Absenderadresse
// passt - sonst wuerde jedes nRF-Geraet als Gasflasche erscheinen.
//
// Verbunden (Dienst 00007081-A20B-4D4D-A4DE-7F071DBBC1D8):
//   00007082  Fuellstandbyte wie D2 (lesen/melden)
//   00007083  Konfiguration, 5 Byte: <H Leergewicht (1/100 kg), <H Gasmenge
//             (1/100 kg), Nutzungsmodus
//   00007085  Verlauf (hier nicht benutzt)
//   00007086  Nullabgleich: 0x01 schreiben, Meldung 0x00 = Erfolg, sonst oberes
//             Halbbyte = Warnbits
//   00007087  Messbeginn (hier nicht benutzt - der Sensor-ESP kennt keine Uhrzeit)
// NICHT geprueft (kein Sensor zur Hand): alles hier ist nur am Quelltext des
// Projekts und an von Hand gerechneten Beispielpaketen gemessen.
namespace senso4s {

constexpr uint16_t kMfrIdNew = 0x09CC;
constexpr uint16_t kMfrIdLegacy = 0x0059;     // Nordic - mehrdeutig
constexpr size_t kPayloadLength = 12;
constexpr size_t kMessageLength = 2 + kPayloadLength;
// Ohne Rundruf laenger als das: "keine Daten". Er sendet alle 500 ms, ein Ausfall
// von 20 Minuten heisst also wirklich: ausser Reichweite, leer oder mit der App verbunden.
constexpr uint32_t kTimeoutMs = 20UL * 60UL * 1000UL;

enum Warn : uint8_t { kWarnTemperature = 1, kWarnIncline = 2, kWarnMotion = 4 };

enum class Status : uint8_t {
  Ok = 0,           // gueltiger Fuellstand
  NotReady = 1,     // 0xFF: Nullabgleich fehlt (neues Geraet, neue Batterien)
  BatteryEmpty = 2, // 0xFE
  SetupError = 3,   // 0xFC: Gewicht/Gasmenge ausserhalb des Bereichs
  Startup = 4,      // 0xF1..0xF7: Anlaufwarnung, kein Messwert
  Unknown = 5,
};

enum class Result : uint8_t { Ok, WrongId, WrongLength, NotSenso4s };

struct Reading {
  bool plus = false;
  uint8_t usage = 5;       // 1 BBQ, 2 Camping, 3 Caravanning, 4 Heizung, 5 Haushalt
  uint8_t warn = 0;        // Warn-Bits
  Status status = Status::Unknown;
  bool levelValid = false;
  uint8_t percent = 0;
  uint8_t batteryPct = 0;
  uint8_t mac[6]{};        // wie im Paket (ungeklaerte Reihenfolge)
};

inline bool levelByteKnown(uint8_t b) {
  return b <= 100 || (b >= 0xF1 && b <= 0xF7) || b == 0xFC || b == 0xFE || b == 0xFF;
}

// Passt die MAC im Paket zur Absenderadresse (vorwaerts oder rueckwaerts)?
inline bool macMatches(const uint8_t packetMac[6], const uint8_t addr[6]) {
  if (memcmp(packetMac, addr, 6) == 0) return true;
  for (int i = 0; i < 6; ++i) if (packetMac[i] != addr[5 - i]) return false;
  return true;
}

// data = Herstellerdaten MIT 2-Byte-ID, wie NimBLE sie liefert. addr = Absender
// (6 Byte, wie "aa:bb:..." gelesen) oder nullptr; nameIsSenso4s = Geraetename "SENSO4S".
inline Result decode(const uint8_t* data, size_t length, const uint8_t* addr,
                     bool nameIsSenso4s, Reading& out) {
  out = Reading{};
  if (!data || length < 2) return Result::WrongLength;
  const uint16_t id = static_cast<uint16_t>(data[0] | (data[1] << 8));
  if (id != kMfrIdNew && id != kMfrIdLegacy) return Result::WrongId;
  if (length != kMessageLength) return Result::WrongLength;
  const uint8_t* p = data + 2;
  const uint8_t flags = p[0], level = p[1], battery = p[4];
  const uint8_t* mac = p + 6;
  if (id == kMfrIdLegacy && !nameIsSenso4s) {
    // Mehrdeutige ID: jedes Feld muss stimmen und die MAC zur Absenderadresse passen.
    const uint8_t usage = flags & 0x0F;
    if (usage < 1 || usage > 5) return Result::NotSenso4s;
    if (!levelByteKnown(level)) return Result::NotSenso4s;
    if (battery > 100) return Result::NotSenso4s;
    if (!addr || !macMatches(mac, addr)) return Result::NotSenso4s;
  }
  const uint8_t modelNibble = flags >> 4;
  out.plus = modelNibble < 0x8;
  uint8_t usage = flags & 0x0F;
  if (usage < 1 || usage > 5) usage = 5;
  if (!out.plus && usage == 3) usage = 5;            // Caravanning gibt es nur beim PLUS
  out.usage = usage;
  out.warn = out.plus ? (modelNibble & 0x7) : 0;
  out.batteryPct = battery > 100 ? 100 : battery;
  memcpy(out.mac, mac, 6);
  if (level <= 100) { out.status = Status::Ok; out.levelValid = true; out.percent = level; }
  else if (level == 0xFF) out.status = Status::NotReady;
  else if (level == 0xFE) out.status = Status::BatteryEmpty;
  else if (level == 0xFC) out.status = Status::SetupError;
  else if (level >= 0xF1 && level <= 0xF7) {
    out.status = Status::Startup;
    out.warn |= static_cast<uint8_t>(level - 0xF0);
  } else out.status = Status::Unknown;
  return Result::Ok;
}

// ---- Konfiguration (Merkmal 00007083) ---------------------------------------
struct Config {
  float emptyKg = 0;
  float capacityKg = 0;
  uint8_t usage = 5;
};
// Wertebereiche laut Fehlertext des Projekts: Leergewicht 3..45 kg, Gasmenge bis 30 kg.
inline bool configValid(float emptyKg, float capacityKg, uint8_t usage) {
  if (!(emptyKg >= 3.0F && emptyKg <= 45.0F)) return false;
  if (!(capacityKg >= 0.5F && capacityKg <= 30.0F)) return false;
  return usage >= 1 && usage <= 5;
}
inline uint16_t toDag(float kg) { return static_cast<uint16_t>(lroundf(kg * 100.0F)); }
inline void buildConfig(const Config& c, uint8_t out[5]) {
  const uint16_t e = toDag(c.emptyKg), g = toDag(c.capacityKg);
  out[0] = static_cast<uint8_t>(e & 0xFF); out[1] = static_cast<uint8_t>(e >> 8);
  out[2] = static_cast<uint8_t>(g & 0xFF); out[3] = static_cast<uint8_t>(g >> 8);
  out[4] = c.usage;
}
inline bool parseConfig(const uint8_t* d, size_t n, Config& c) {
  if (!d || n != 5) return false;
  c.emptyKg = static_cast<uint16_t>(d[0] | (d[1] << 8)) / 100.0F;
  c.capacityKg = static_cast<uint16_t>(d[2] | (d[3] << 8)) / 100.0F;
  c.usage = d[4];
  return true;
}
// Meldung des Nullabgleichs: 0 = Erfolg; sonst Warnbits im oberen Halbbyte.
inline bool zeroSucceeded(uint8_t result) { return result == 0; }
inline uint8_t zeroWarnBits(uint8_t result) { return (result >> 4) & 0x0F; }

// ---- Zustand -------------------------------------------------------------------
class State {
 public:
  struct Snapshot {
    bool seen = false;       // seit der Wahl mindestens ein Rundruf gehoert
    bool valid = false;      // gueltiger Fuellstand und Rundruf nicht veraltet
    bool fresh = false;      // Rundruf nicht veraltet
    uint8_t percent = 0;
    int8_t rssi = 0;
    uint32_t ageMs = 0;      // seit dem letzten Rundruf
    Reading reading{};
  };

  // Alles 0 = kein Sensor ausgewaehlt. Eine neue Wahl vergisst den alten Wert.
  void setTarget(const uint8_t mac[6]) {
    memcpy(mac_, mac, 6);
    hasTarget_ = false;
    for (int i = 0; i < 6; ++i) if (mac_[i]) hasTarget_ = true;
    seen_ = false; last_ = Reading{}; rssi_ = 0; lastSeenMs_ = 0;
  }
  bool hasTarget() const { return hasTarget_; }
  const uint8_t* target() const { return mac_; }
  bool isTarget(const uint8_t addr[6]) const { return hasTarget_ && memcmp(mac_, addr, 6) == 0; }

  void feed(const Reading& r, int8_t rssi, uint32_t now) {
    last_ = r; rssi_ = rssi; seen_ = true; lastSeenMs_ = now;
  }

  Snapshot snapshot(uint32_t now) const {
    Snapshot s;
    s.seen = seen_;
    if (!seen_) return s;
    s.reading = last_;
    s.rssi = rssi_;
    s.ageMs = now - lastSeenMs_;
    s.fresh = s.ageMs <= kTimeoutMs;
    s.valid = s.fresh && last_.levelValid;
    s.percent = last_.percent;
    return s;
  }

 private:
  uint8_t mac_[6]{};
  bool hasTarget_ = false;
  bool seen_ = false;
  Reading last_{};
  int8_t rssi_ = 0;
  uint32_t lastSeenMs_ = 0;
};

}  // namespace senso4s
