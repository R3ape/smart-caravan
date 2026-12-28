#pragma once
// Klimasensor (BME280 oder BMP280) am freien I2C-Anschluss des Displays.
// Der Bus ist derselbe wie beim Touch-Controller und dem Portexpander
// (GPIO 8/9): Zugriffe duerfen ausschliesslich aus loop() kommen, und der
// Sensor wird nur selten und im Einzelmessbetrieb gelesen.
#include <Adafruit_BME280.h>
#include <Adafruit_BMP280.h>
#include <cstdint>

class InnenSensor {
 public:
  enum class Typ : uint8_t { Keiner = 0, Bmp280 = 1, Bme280 = 2 };

  // Regelmaessig aus loop() aufrufen. aktiv=false: den Bus gar nicht anfassen.
  // Liefert true, wenn es einen neuen Messwert gab.
  bool tick(uint32_t nowMs, bool aktiv);

  Typ typ() const { return typ_; }
  uint8_t adresse() const { return adresse_; }
  bool gueltig(uint32_t nowMs) const {
    return typ_ != Typ::Keiner && lastOkMs_ != 0 && (nowMs - lastOkMs_) < kGueltigMs;
  }
  float tempC() const { return tempC_; }
  float feuchte() const { return feuchte_; }   // NAN beim BMP280
  float druckHPa() const { return druckHPa_; }

  static constexpr uint32_t kMessAbstandMs = 10000;   // alle 10 s
  static constexpr uint32_t kGueltigMs = 45000;       // so lange gilt der letzte Wert

 private:
  bool suchen(uint32_t nowMs);
  void aufgeben(uint32_t nowMs);
  static uint8_t leseKennung(uint8_t adresse);

  Adafruit_BME280 bme_;
  Adafruit_BMP280 bmp_;
  Typ typ_ = Typ::Keiner;
  uint8_t adresse_ = 0;
  uint8_t fehler_ = 0;          // Fehlmessungen in Folge
  uint8_t suchFehler_ = 0;      // erfolglose Suchen in Folge (steuert den Abstand)
  uint32_t naechsteSucheMs_ = 0;
  uint32_t naechsteMessungMs_ = 0;
  uint32_t lastOkMs_ = 0;
  float tempC_ = 0, feuchte_ = 0, druckHPa_ = 0;
};
