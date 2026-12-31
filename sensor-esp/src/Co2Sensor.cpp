#include "Co2Sensor.h"

#include <Arduino.h>
#include <Wire.h>

namespace {
constexpr uint8_t kAdresse = 0x62;

// Die beiden langsamen Befehle der Bibliothek warten mit delay(500) bzw. delay(400).
// Sie werden hier selbst gesendet, das Warten uebernimmt der Ablauf in Co2Machine.
bool sende(uint16_t befehl) {
  Wire.beginTransmission(kAdresse);
  Wire.write(static_cast<uint8_t>(befehl >> 8));
  Wire.write(static_cast<uint8_t>(befehl & 0xFF));
  return Wire.endTransmission() == 0;
}

uint8_t crc8(const uint8_t* d, size_t n) {   // Sensirion: Polynom 0x31, Start 0xFF
  uint8_t c = 0xFF;
  for (size_t i = 0; i < n; ++i) {
    c ^= d[i];
    for (int b = 0; b < 8; ++b) c = (c & 0x80) ? static_cast<uint8_t>((c << 1) ^ 0x31) : static_cast<uint8_t>(c << 1);
  }
  return c;
}
}  // namespace

bool Co2Sensor::Bus::probe() {
  lib.begin(Wire, kAdresse);
  Wire.beginTransmission(kAdresse);
  return Wire.endTransmission() == 0;
}

bool Co2Sensor::Bus::stop() { return sende(0x3F86); }

bool Co2Sensor::Bus::start(bool asc) {
  return lib.setAutomaticSelfCalibrationEnabled(asc ? 1 : 0) == 0 && lib.startPeriodicMeasurement() == 0;
}

bool Co2Sensor::Bus::dataReady(bool& ready) { return lib.getDataReadyStatus(ready) == 0; }

bool Co2Sensor::Bus::read(uint16_t& ppm) {
  float t = 0, rh = 0;   // bewusst verworfen: Innenwerte liefert der BME280
  return lib.readMeasurement(ppm, t, rh) == 0;
}

void Co2Sensor::Bus::pressure(uint32_t pa) { lib.setAmbientPressure(pa); }

bool Co2Sensor::Bus::frcSend(uint16_t ppm) {
  const uint8_t arg[2] = {static_cast<uint8_t>(ppm >> 8), static_cast<uint8_t>(ppm & 0xFF)};
  Wire.beginTransmission(kAdresse);
  Wire.write(0x36);
  Wire.write(0x2F);
  Wire.write(arg, 2);
  Wire.write(crc8(arg, 2));
  return Wire.endTransmission() == 0;
}

bool Co2Sensor::Bus::frcRead() {
  if (Wire.requestFrom(kAdresse, static_cast<uint8_t>(3)) != 3) return false;
  uint8_t r[3];
  for (uint8_t& b : r) b = static_cast<uint8_t>(Wire.read());
  return crc8(r, 2) == r[2] && !(r[0] == 0xFF && r[1] == 0xFF);   // 0xFFFF = gescheitert
}

void Co2Sensor::Bus::found() {
  logged = false;
  Serial.println("CO2: SCD41 gefunden (0x62)");
}

void Co2Sensor::Bus::missing() {
  if (logged) return;   // nur einmal melden, nicht bei jeder erneuten Suche
  logged = true;
  Serial.println("CO2: kein SCD41 an 0x62 - erneute Suche alle 60 s");
}
