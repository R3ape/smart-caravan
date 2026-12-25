#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

// Mopeka-Pro-Sensor (BLE): Dekodierung der Rundrufe. BEWUSST ohne Arduino- und
// NimBLE-Abhaengigkeit, damit sie auf dem Rechner nachgerechnet werden kann
// (tests/host/test_mopeka.cpp) - genau wie Lagewinkel.h und Feuchte.h.
//
// Quelle der Dekodierung: ESPHome, Komponente "mopeka_pro_check"
// (esphome/components/mopeka_pro_check/mopeka_pro_check.cpp), gelesen und
// gegen die Beschreibung des Auftrags abgeglichen:
//
//   Nutzdaten: 10 Byte NACH der 2-Byte-Hersteller-ID 0x0059.
//   NimBLE liefert getManufacturerData() aber MIT der ID (little endian:
//   59 00), also 12 Byte. decode() erwartet genau diese 12 Byte.
//
//   Byte 0  Hardware-ID. ESPHome nimmt 0x03, 0x06, 0x08, 0x0C an; alle anderen
//           (auch 0x04 "Top-Down" und 0x05 "Wasser") werden abgelehnt.
//   Byte 1  Batterie: (Byte1 & 0x7F) / 32  Volt
//   Byte 2  Temperatur: (Byte2 & 0x7F) - 40  Grad C
//   Byte 3+4  Laufzeit: (Byte4 << 8 | Byte3) & 0x3FFF
//             Qualitaet: Byte4 >> 6   (0 = schlecht ... 3 = gut)
//   Hoehe (mm, Propan) = Laufzeit * (0.573045 - 0.002822*t - 0.00000535*t*t)
//           ACHTUNG: t ist hier der ROHWERT aus Byte 2 (= Grad C + 40) und NICHT
//           die Temperatur in Grad C. Das ist in ESPHome so (raw_t) und aendert
//           die Hoehe bei 20 Grad C um rund ein Drittel.
//   Bytes 5..9: Beschleunigung und MAC-Anteil. ESPHome wertet sie nicht aus;
//           hier wird nur ihre Laenge gepruft.
//   Bit 7 von Byte 2: laut Auftrag Tasten-/Sync-Flag. In ESPHome NICHT
//           vorhanden und daher hier unbestaetigt. Es wird nur ausmaskiert.
namespace mopeka {

constexpr uint16_t kManufacturerId = 0x0059;
constexpr size_t kPayloadLength = 10;
constexpr size_t kMessageLength = 2 + kPayloadLength;

// Wie ESPHome: Qualitaet 0 und 1 gelten als unbrauchbar.
constexpr uint8_t kMinQuality = 2;
// Ohne gueltiges Paket laenger als das gilt der Wert als veraltet.
constexpr uint32_t kTimeoutMs = 30UL * 60UL * 1000UL;

enum class Result : uint8_t { Ok, WrongId, WrongLength, UnsupportedHardware };

struct Reading {
  uint8_t hardwareId = 0;
  uint8_t quality = 0;       // 0..3
  uint8_t rawTemp = 0;       // Byte 2 & 0x7F  (Grad C + 40)
  uint16_t rawTime = 0;      // 14 Bit
  int8_t tempC = 0;
  float batteryV = 0;
  float heightMm = 0;        // Fuellhoehe Propan, ungefiltert
};

inline bool hardwareSupported(uint8_t id) {
  return id == 0x03 || id == 0x06 || id == 0x08 || id == 0x0C;
}

inline float heightFromRaw(uint16_t rawTime, uint8_t rawTemp) {
  const double t = rawTemp;
  const double faktor = 0.573045 + (-0.002822) * t + (-0.00000535) * t * t;
  return static_cast<float>(rawTime * faktor);
}

// Batterieprozent wie ESPHome (CR2032: 2,2 V leer, 2,85 V voll).
inline uint8_t batteryPercent(float volt) {
  const float p = (volt - 2.2F) / 0.65F * 100.0F;
  if (!(p > 0.0F)) return 0;
  if (p > 100.0F) return 100;
  return static_cast<uint8_t>(p);
}

// data = Herstellerdaten MIT 2-Byte-ID, wie NimBLE sie liefert.
inline Result decode(const uint8_t* data, size_t length, Reading& out) {
  out = Reading{};
  if (!data || length < 2) return Result::WrongLength;
  const uint16_t id = static_cast<uint16_t>(data[0] | (data[1] << 8));
  if (id != kManufacturerId) return Result::WrongId;
  if (length != kMessageLength) return Result::WrongLength;
  const uint8_t* d = data + 2;
  if (!hardwareSupported(d[0])) return Result::UnsupportedHardware;
  out.hardwareId = d[0];
  out.batteryV = (d[1] & 0x7F) / 32.0F;
  out.rawTemp = d[2] & 0x7F;
  out.tempC = static_cast<int8_t>(static_cast<int>(out.rawTemp) - 40);
  out.rawTime = static_cast<uint16_t>(((d[4] << 8) | d[3]) & 0x3FFF);
  out.quality = static_cast<uint8_t>(d[4] >> 6);
  out.heightMm = heightFromRaw(out.rawTime, out.rawTemp);
  return Result::Ok;
}

// Fuellhoehe -> Prozent zwischen "leer" und "voll". NAN bei unbrauchbarer
// Kalibrierung (voll nicht deutlich ueber leer).
inline float percentFromHeight(float heightMm, float emptyMm, float fullMm) {
  if (!(fullMm > emptyMm + 1.0F) || !isfinite(heightMm)) return NAN;
  float p = (heightMm - emptyMm) / (fullMm - emptyMm) * 100.0F;
  if (p < 0.0F) p = 0.0F;
  if (p > 100.0F) p = 100.0F;
  return p;
}

// Zustand eines gewaehlten Sensors: nimmt Rundrufe entgegen, verwirft schlechte
// Messungen, glaettet per Median ueber die letzten Werte und erkennt veraltete
// Daten. Rein rechnerisch; die Zeit kommt von aussen (millis()).
class State {
 public:
  struct Snapshot {
    bool seen = false;        // seit Start oder Wahl mindestens ein Paket gehoert
    bool valid = false;       // gueltiger, nicht veralteter Fuellstand
    uint8_t quality = 0;      // Qualitaet des letzten Pakets
    uint8_t hardwareId = 0;
    int8_t tempC = 0;
    int8_t rssi = 0;
    float batteryV = 0;
    float heightMm = NAN;     // gefiltert (Median)
    float rawHeightMm = NAN;  // letzte gute Einzelmessung
    uint32_t ageMs = 0;       // seit der letzten GUTEN Messung
  };

  // Alles 0 = kein Sensor gewaehlt: nichts wird angenommen.
  void setTarget(const uint8_t mac[6]) {
    memcpy(mac_, mac, 6);
    hasTarget_ = false;
    for (int i = 0; i < 6; ++i) if (mac[i]) hasTarget_ = true;
    reset();
  }
  bool hasTarget() const { return hasTarget_; }
  const uint8_t* target() const { return mac_; }

  void reset() {
    count_ = next_ = 0;
    seen_ = haveGood_ = false;
    last_ = Reading{};
    lastRssi_ = 0;
  }

  // Liefert true, wenn das Paket vom gewaehlten Sensor stammt UND dekodierbar
  // war (auch bei schlechter Qualitaet - Batterie und Temperatur gelten trotzdem).
  bool feed(const uint8_t mac[6], const uint8_t* data, size_t length,
            int8_t rssi, uint32_t now) {
    if (!hasTarget_ || memcmp(mac, mac_, 6) != 0) return false;
    Reading r;
    if (decode(data, length, r) != Result::Ok) return false;
    last_ = r;
    lastRssi_ = rssi;
    seen_ = true;
    if (r.quality < kMinQuality) return true;   // Hoehe verwerfen
    // Nach langer Funkstille mit leerem Puffer neu beginnen: alte Werte
    // duerfen den ersten neuen nicht mitziehen.
    if (haveGood_ && now - lastGoodMs_ > kTimeoutMs) { count_ = next_ = 0; }
    heights_[next_] = r.heightMm;
    next_ = (next_ + 1) % kWindow;
    if (count_ < kWindow) ++count_;
    lastGoodMs_ = now;
    haveGood_ = true;
    return true;
  }

  Snapshot snapshot(uint32_t now) const {
    Snapshot s;
    s.seen = seen_;
    if (!seen_) return s;
    s.quality = last_.quality;
    s.hardwareId = last_.hardwareId;
    s.tempC = last_.tempC;
    s.batteryV = last_.batteryV;
    s.rssi = lastRssi_;
    if (haveGood_) {
      s.ageMs = now - lastGoodMs_;
      s.valid = s.ageMs <= kTimeoutMs && count_ > 0;
      if (s.valid) {
        s.heightMm = median();
        const uint8_t newest = (next_ + kWindow - 1) % kWindow;
        s.rawHeightMm = heights_[newest];
      }
    }
    return s;
  }

 private:
  static constexpr uint8_t kWindow = 5;
  uint8_t mac_[6]{};
  bool hasTarget_ = false;
  bool seen_ = false;
  bool haveGood_ = false;
  Reading last_{};
  int8_t lastRssi_ = 0;
  float heights_[kWindow]{};
  uint8_t count_ = 0, next_ = 0;
  uint32_t lastGoodMs_ = 0;

  float median() const {
    float s[kWindow];
    for (uint8_t i = 0; i < count_; ++i) s[i] = heights_[i];
    for (uint8_t i = 1; i < count_; ++i) {          // Einfuegesortierung, n <= 5
      const float v = s[i];
      int j = i - 1;
      while (j >= 0 && s[j] > v) { s[j + 1] = s[j]; --j; }
      s[j + 1] = v;
    }
    return (count_ % 2) ? s[count_ / 2] : 0.5F * (s[count_ / 2 - 1] + s[count_ / 2]);
  }
};

}  // namespace mopeka
