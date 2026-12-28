#include "InnenSensor.h"

#include <Arduino.h>
#include <Wire.h>
#include <cmath>

// Erst fragen, WAS am Bus haengt (Register 0xD0), dann den passenden Treiber
// starten - wie bei der Sensor-Box. HW-611-Module werden als BME280 verkauft,
// tragen aber meist einen BMP280; die Bibliothek lehnt den falschen Baustein ab.
uint8_t InnenSensor::leseKennung(uint8_t adresse) {
  Wire.beginTransmission(adresse);
  Wire.write(0xD0);
  if (Wire.endTransmission(false) != 0) return 0;
  if (Wire.requestFrom(adresse, static_cast<uint8_t>(1)) != 1) return 0;
  return static_cast<uint8_t>(Wire.read());
}

bool InnenSensor::suchen(uint32_t nowMs) {
  static const uint8_t adressen[2] = {0x76, 0x77};
  for (uint8_t adr : adressen) {
    const uint8_t kennung = leseKennung(adr);
    if (kennung == 0x60) {                                         // BME280, mit Feuchte
      if (!bme_.begin(adr, &Wire)) continue;
      bme_.setSampling(Adafruit_BME280::MODE_FORCED, Adafruit_BME280::SAMPLING_X2,
                       Adafruit_BME280::SAMPLING_X4, Adafruit_BME280::SAMPLING_X1,
                       Adafruit_BME280::FILTER_OFF);
      typ_ = Typ::Bme280;
    } else if (kennung == 0x58 || kennung == 0x56 || kennung == 0x57) {   // BMP280
      if (!bmp_.begin(adr)) continue;   // Adafruit_BMP280 nutzt standardmaessig Wire
      bmp_.setSampling(Adafruit_BMP280::MODE_FORCED, Adafruit_BMP280::SAMPLING_X2,
                       Adafruit_BMP280::SAMPLING_X4, Adafruit_BMP280::FILTER_OFF);
      typ_ = Typ::Bmp280;
    } else {
      continue;
    }
    adresse_ = adr;
    fehler_ = 0;
    suchFehler_ = 0;
    naechsteMessungMs_ = nowMs;   // gleich messen
    return true;
  }
  return false;
}

// Nach mehreren Fehlmessungen den Baustein vergessen und neu suchen (Kabel
// gezogen, Wackelkontakt). Der Abstand der Suchen waechst bis 2 Minuten, damit
// ein nie angeschlossener Sensor den Bus nicht dauernd beschaeftigt.
void InnenSensor::aufgeben(uint32_t nowMs) {
  typ_ = Typ::Keiner;
  lastOkMs_ = 0;
  if (suchFehler_ < 4) ++suchFehler_;
  const uint32_t wartMs = 10000UL << (suchFehler_ - 1);        // 10, 20, 40, 80 s
  naechsteSucheMs_ = nowMs + (wartMs > 120000UL ? 120000UL : wartMs);
}

bool InnenSensor::tick(uint32_t nowMs, bool aktiv) {
  if (!aktiv) {                      // ausgeschaltet: Bus in Ruhe lassen
    if (typ_ != Typ::Keiner) { typ_ = Typ::Keiner; lastOkMs_ = 0; }
    suchFehler_ = 0;
    naechsteSucheMs_ = 0;
    return false;
  }
  if (typ_ == Typ::Keiner) {
    if (static_cast<int32_t>(nowMs - naechsteSucheMs_) < 0) return false;
    if (!suchen(nowMs)) { aufgeben(nowMs); return false; }
  }
  if (static_cast<int32_t>(nowMs - naechsteMessungMs_) < 0) return false;
  naechsteMessungMs_ = nowMs + kMessAbstandMs;

  // Einzelmessbetrieb statt Dauerlauf: der Baustein erwaermt sich im Dauerlauf
  // selbst (Datenblatt), und wir lesen ohnehin nur alle 10 s.
  float t, f = NAN, p;
  if (typ_ == Typ::Bme280) {
    if (!bme_.takeForcedMeasurement()) { if (++fehler_ >= 3) aufgeben(nowMs); return false; }
    t = bme_.readTemperature(); f = bme_.readHumidity(); p = bme_.readPressure() / 100.0F;
    if (!std::isfinite(f)) t = NAN;
  } else {
    if (!bmp_.takeForcedMeasurement()) { if (++fehler_ >= 3) aufgeben(nowMs); return false; }
    t = bmp_.readTemperature(); p = bmp_.readPressure() / 100.0F;
  }
  if (!std::isfinite(t) || t < -50.0F || t > 80.0F) {
    if (++fehler_ >= 3) aufgeben(nowMs);
    return false;
  }
  fehler_ = 0;
  tempC_ = t; feuchte_ = f; druckHPa_ = p;
  lastOkMs_ = nowMs ? nowMs : 1;
  return true;
}
