#pragma once
// Versteckter Testmodus: simuliert Aussen-/Innentemperatur, Wasserstand, Landstrom und CO2.
// Nur im RAM (nach einem Neustart aus) und nach 10 Minuten von selbst beendet.
// Die Werte gehen NUR in Anzeige, Warnungen und Schnittstelle (anzeigeTelemetry()),
// nie in die gespeicherte Telemetrie und damit nie in Verlauf oder Kosten.
#include <stdint.h>
#include "Telemetry.h"

namespace testmodus {

constexpr uint32_t kDauerMs = 10UL * 60UL * 1000UL;

struct Stand {
  bool an = false;
  uint32_t seit = 0;
  int aussenC = 10, innenC = 20, wasserProzent = 50, landstromW = 500, co2Ppm = 600;

  void start(uint32_t now) { an = true; seit = now; }
  void ende() { an = false; }
  uint32_t restMs(uint32_t now) {
    if (an && now - seit >= kDauerMs) an = false;
    return an ? kDauerMs - (now - seit) : 0;
  }
  bool aktiv(uint32_t now) { return restMs(now) > 0; }

  void anwenden(Telemetry& t, uint32_t now) {
    if (!aktiv(now)) return;
    if (!t.sensorOnline) t.moduleOnline = 0;      // alte Werte anderer Module nicht wiederbeleben
    t.sensorOnline = true;
    t.lastSensorMs = now;
    t.moduleOnline |= BLE_ONLINE_BME280 | BLE_ONLINE_DS18B20 | BLE_ONLINE_TANK;
    t.insideC = static_cast<float>(innenC);
    t.feuchteTempC = NAN;
    t.outsideC = static_cast<float>(aussenC);
    t.waterPercent = static_cast<float>(wasserProzent);
    t.waterLiters = t.tankCapacityL * wasserProzent / 100.0F;
    t.shoreConfigured = t.shoreOnline = t.shoreCurrentKnown = true;
    t.shoreW = static_cast<float>(landstromW);
    t.shoreVoltage = 230.0F;
    t.shoreCurrent = landstromW / 230.0F;
    t.co2Known = true;
    t.co2State = CO2_STATE_READY;
    t.co2AgeS = 1;
    t.co2Ppm = static_cast<uint16_t>(co2Ppm);
    t.co2Level = co2Ppm >= 2000 ? 2 : co2Ppm >= 1000 ? 1 : 0;
  }
};

inline Stand& stand() { static Stand s; return s; }

}  // namespace testmodus
