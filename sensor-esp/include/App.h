#pragma once

#include <NimBLEDevice.h>
#include <Preferences.h>
#include "BleLink.h"
#include "Co2Sensor.h"
#include "I2cSensors.h"
#include "OtaFormat.h"
#include "JbdBms.h"
#include "MopekaDecode.h"
#include "Senso4s.h"
#include "TemperatureSensors.h"
#include "VeDirect.h"
#include "VictronBle.h"
#include "WaterTank.h"

class App {
 public:
  void begin();
  void tick();

  // Von den BLE-Callbacks aufgerufen (oeffentlich, da freie Callback-Klassen).
  void applyCalibration(const uint8_t* data, size_t length);
  void handleCommand(const uint8_t* data, size_t length);
  void refreshCalibrationChar();
  void collectScanCandidate(NimBLEAdvertisedDevice* device);  // aus Scan-Observer
  void noteScanFinished();   // Ende eines Scanfensters (aus NimBLE-Callback)
  void handleOtaPacket(const uint8_t* data, size_t length);
  void abortOta();
  void feedMopeka(NimBLEAdvertisedDevice* device);  // aus Scan-Observer (BLE-Host-Task)
  void feedSenso4s(NimBLEAdvertisedDevice* device); // aus Scan-Observer (BLE-Host-Task)

 private:
  I2cSensors i2c_;
  TemperatureSensors temperatures_;
  WaterTank water_;
  VeDirect veDirect_;
  VictronBle victronBle_;
  JbdBms bms_;
  Preferences preferences_;
  bool demoEnabled_ = false;
  // Gaswaage-Kalibrierung (HX711): Tara-Offset (Rohwert leer), Flaschen-Leergewicht(kg), Kapazitaet(kg).
  long gasOffset_ = 0;
  float gasBottleTareKg_ = 0;
  float gasCapacityKg_ = 11.0F;
  long readGasRaw();  // HX711 24-bit Rohwert (nur sinnvoll wenn Waage verbaut)
  bool gasReadOk_ = false;        // letzter HX711-Lesevorgang erfolgreich?
  bool gasValueValid_ = false;    // liegt ein brauchbarer, kalibrierter Wert vor?
  long gasLastRaw_ = 0;
  float gasScale_ = 1.0F;   // Rohwerte je Kilogramm; 1.0 = noch nicht kalibriert
  uint32_t lastGasSampleAt_ = 0;

  // --- Gas-Quelle ---------------------------------------------------------
  // gasSource_ ist die GEWAEHLTE Quelle (NVS "gasSrc", Vorgabe HX711 - so
  // verhaelt sich ein Update wie bisher). Wirksam ist sie nur bei gesetztem
  // MOD_GAS; "Aus" ist also das abgeschaltete Modul, siehe gasEffective().
  uint8_t gasSource_ = GAS_SRC_HX711;
  bool gasReaderDisplay_ = false;   // true: das Display liest Mopeka/Senso4s selbst mit
  uint8_t gasEffective() const {
    if (!(modulesMask_ & MOD_GAS)) return GAS_SRC_OFF;
    return (gasSource_ == GAS_SRC_MOPEKA || gasSource_ == GAS_SRC_SENSO4S) ? gasSource_ : GAS_SRC_HX711;
  }
  // Ergebnis der HX711-Rechnung aus buildTelemetry(), fuer den Gas-Bericht.
  float gasReportPct_ = NAN, gasReportKg_ = NAN;
  // Mopeka: Zustand wird im BLE-Host-Task gefuellt und im Haupttask gelesen.
  mopeka::State mopeka_;
  portMUX_TYPE mopekaMux_ = portMUX_INITIALIZER_UNLOCKED;
  uint8_t mopekaMac_[6]{};
  float mopekaEmptyMm_ = 0, mopekaFullMm_ = 0;   // 0/0 = nicht kalibriert
  // Senso4s: kurze Verbindung, der Sensor liefert den Prozentwert selbst.
  Senso4sClient senso4s_;
  uint8_t senso4sMac_[6]{};   // nur Haupttask (Auswahl/Scanbericht)
  NimBLECharacteristic* gasChar_ = nullptr;
  NimBLECharacteristic* bmsReportChar_ = nullptr;
  // CO2: Befehle kommen aus dem BLE-Task, ausgefuehrt werden sie im Haupttask (I2C).
  Co2Sensor co2_;
  NimBLECharacteristic* co2Char_ = nullptr;
  volatile bool co2ConfigReq_ = false;
  volatile uint8_t co2Mode_ = 0, co2Asc_ = 1;
  volatile uint16_t co2CalibrateReq_ = 0;
  uint8_t co2Seq_ = 0;
  void tickCo2();
  void publishCo2();
  void buildGasReport(BleGasReport& out);
  void publishGas();
  void applyGasToTelemetry(BleTelemetry& out, const BleGasReport& gas);
  void setMopekaTarget(const uint8_t mac[6]);
  void setSenso4sTarget(const uint8_t mac[6]);
  // Wurde ein Kandidat SICHER erkannt (JBD-Dienstkennung bzw. Victron-
  // Herstellerdaten) oder nur ueber das weite Netz "hat einen Namen"? Steht
  // absichtlich NICHT im Protokoll: die Unterscheidung wird beim Versand
  // ausgewertet und verlaesst das Geraet nie, siehe updateScanChar().
  bool scanStrict_[6]{};
  // Vom Display gesetzte Aktiv-Maske (MOD_*). Deaktivierte Module werden nicht
  // mehr abgefragt und melden offline. Default alle an -> unveraendertes Verhalten.
  uint16_t modulesMask_ = 0xFFFF;
  uint8_t victronPrio_ = 0;  // VICTRON_PRIO_* (0=Auto)

  NimBLECharacteristic* telemetryChar_ = nullptr;
  NimBLECharacteristic* calibrationChar_ = nullptr;
  NimBLECharacteristic* commandChar_ = nullptr;
  NimBLECharacteristic* scanChar_ = nullptr;
  NimBLECharacteristic* otaStatusChar_ = nullptr;
  OtaHeader otaHeader_{};
  OtaDigest otaDigest_;
  OtaBleStatus otaStatus_{};
  uint16_t otaHeaderBytes_ = 0;
  volatile uint32_t otaRebootAt_ = 0;
  void otaFail(uint8_t error);
  void otaPublishStatus();
  bool otaAcceptData(const uint8_t* payload, size_t bytes);   // gemeinsam fuer Op 3 und Op 5
  bool otaBusy() const { return otaStatus_.phase == 1 || otaStatus_.phase == 2; }
  bool otaQuiet_ = false;       // Funk waehrend der Uebertragung freigehalten
  uint32_t otaDropped_ = 0;     // verworfene Pakete (Luecke/Wiederholung), nur Diagnose
  uint32_t lastNotifyAt_ = 0;

  // Manuelle BMS/Victron-Geraetesuche
  // scanReport_ wird aus dem BLE-Host-Task (collectScanCandidate) gefuellt und
  // im Haupttask gelesen/gesendet. Der Notify-Aufruf gehoert NICHT in den
  // kritischen Abschnitt - dafuer das Flag.
  portMUX_TYPE scanMux_ = portMUX_INITIALIZER_UNLOCKED;
  volatile bool scanReportDirty_ = false;
  BleScanReport scanReport_{};
  bool scanActive_ = false;
  uint32_t scanEndAt_ = 0;
  uint8_t scanRole_ = BLE_DEV_BMS;
  // Scan-Start NUR im Haupt-Task (tick) ausfuehren, nie im BLE-Callback:
  // NimBLEScan stop/start aus dem Host-Task-Callback laeuft nicht real.
  volatile bool scanStartReq_ = false;
  volatile uint8_t scanStartRole_ = BLE_DEV_BMS;
  // Kalibrierung im Haupttask ausfuehren: dort wird auch das Messfenster gefuellt.
  portMUX_TYPE levelCommandMux_ = portMUX_INITIALIZER_UNLOCKED;
  int8_t pendingLevelCommand_ = -1;

  // Gemeinsamer BLE-Scan als eigenstaendige Infrastruktur (Phase 4.2/4.4).
  // Wer ihn braucht, meldet Bedarf an; niemand betreibt mehr einen eigenen.
  void serviceScan();
  bool passiveScanNeeded() const;
  uint32_t scanEndsAt_ = 0;      // laufendes Fenster (0 = kein Scan)
  uint32_t nextScanAt_ = 0;      // fruehester naechster Beginn
  bool scanRunning_ = false;

  void beginBle();
  void buildTelemetry(BleTelemetry& out);
  void publishTelemetry();
  void startDeviceScan(uint8_t role);
  void selectDevice(uint8_t role, const uint8_t* mac);
  void clearDevice(uint8_t role);
  void updateScanChar(bool notify);
  void updateRomChar();   // DS18B20-Liste melden
};
