#pragma once

#include <Arduino.h>
#include <NimBLEDevice.h>
#include "BleLink.h"
#include "GasBericht.h"

// Liest die Funk-Gassensoren (Mopeka Pro, Senso4s) am DISPLAY mit, wenn dieses als
// Lesegeraet gewaehlt ist (Einstellung "Gelesen von"). Der Sensor-ESP hoert dann nicht mehr
// nach ihnen. Beide senden ihre Werte im Rundruf; es gibt keine Verbindung.
//
// Gescannt wird in kurzen Fenstern (kScanMs alle kPeriodeMs) statt dauernd: Das Display
// betreibt gleichzeitig den WLAN-Zugangspunkt und die Verbindung zum Sensor-ESP, und ein
// Dauerscan wuerde beides stoeren. Alles BLE-Anfassen geschieht im Sensor-Task, wie bei
// SensorLink (NimBLEScan ist ein Singleton).
class GasLeser {
 public:
  static constexpr uint32_t kScanMs = 2000;       // Dauer eines Mithoer-Fensters
  static constexpr uint32_t kPeriodeMs = 6000;    // Abstand der Fensteranfaenge

  // Aus dem Sensor-Task. aktiv = Display ist Leser UND die Quelle ist Mopeka oder Senso4s.
  void tick(bool aktiv, uint8_t quelle);

  // Sensor festlegen (role BLE_DEV_MOPEKA / BLE_DEV_SENSO4S); alles 0 = keiner. Thread-sicher.
  void setTarget(uint8_t role, const uint8_t mac[6]);
  void reset();    // gehoerte Werte verwerfen (Quellen- oder Sensorwechsel)

  // Kandidatensuche fuer die Auswahlliste (laeuft im naechsten tick()).
  void requestScan(uint8_t role);
  bool copyScan(BleScanReport& out);   // true, wenn je eine Suche lief

  // Letzte gute Mopeka-Fuellhoehe (gefiltert), fuer "als LEER/VOLL merken". false: nichts Gueltiges.
  bool mopekaHoehe(float& mm);

  // Bericht aus dem Gehoerten. false, wenn die Quelle nicht Mopeka/Senso4s ist.
  bool buildReport(uint8_t quelle, const gasbericht::Kalibrierung& kal, float senso4sGasKg, BleGasReport& out);

 private:
  void mithoeren(uint8_t quelle);
  void kandidatenSuche();

  portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  mopeka::State mopeka_;
  senso4s::State senso4s_;
  uint32_t letzterStart_ = 0;
  volatile bool scanReq_ = false;
  volatile uint8_t scanRole_ = BLE_DEV_MOPEKA;
  BleScanReport scanReport_{};
  bool scanKnown_ = false;
};
