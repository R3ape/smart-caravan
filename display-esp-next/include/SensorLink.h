#pragma once

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <FS.h>
#include "BleLink.h"
#include "OtaFormat.h"

// BLE-Central-Verbindung des Displays zum Sensor-ESP. Ersetzt den frueheren
// HTTP-Link. Verbindet sich mit dem gespeicherten Sensor (MAC) oder dem ersten
// Geraet, das den Caravan-Service advertised, abonniert die Telemetrie und
// schreibt Kalibrierung/Kommandos.
//
// Kopplung: Der eigentliche BLE-Scan/-Wechsel darf nur im Sensor-Task laufen
// (NimBLEScan ist ein Singleton, der Web-Server laeuft in loop() auf dem
// anderen Core). Deshalb setzen requestScan()/requestSelect() nur Flags, die
// tick() im Sensor-Task abarbeitet. Ergebnisse liegen als POD unter Spinlock
// vor und werden von copyScanResults() thread-sicher herauskopiert.
class SensorLink : public NimBLEClientCallbacks {
 public:
  void begin(const String& storedMac);
  void tick();  // aus dem Sensor-Task aufrufen; verwaltet (Re)Connect + Kopplung

  bool connected() const { return connected_; }
  // Zaehler statt nur Zustand: Trennung und Wiederverbindung koennen komplett
  // innerhalb EINES tick()-Aufrufs passieren (der Suchlauf liegt darin). Ein
  // Aufrufer, der nur connected() pollt, sieht davon nichts - kurze Ausfaelle
  // tauchten deshalb weder im Protokoll noch in der Diagnose auf.
  uint32_t disconnects() const { return disconnects_; }
  // true, sobald die Verbindung verschluesselt ist. Steht unter /api/system, damit sich das von aussen pruefen laesst.
  bool encrypted() const { return encrypted_; }
  // true NUR bei einem seit dem letzten Aufruf neu eingetroffenen Paket; das
  // Paket wird dabei verbraucht. Der Aufrufer darf den Empfangszeitstempel
  // also genau dann setzen, wenn hier true zurueckkommt.
  bool copyTelemetry(BleTelemetry& out);
  bool copyCalibration(BleCalibration& out);   // true, wenn gelesen
  // Gas-Bericht (seit Fassung 9). true NUR bei einem neu eingetroffenen Bericht.
  bool copyGas(BleGasReport& out);
  bool copyCo2(BleCo2& out);   // true nur bei neuem Bericht
  void onCo2Notify(const uint8_t* data, size_t length);
  size_t copyBmsReport(char* out, size_t cap);   // letzter BMS-Bericht (Fehlersuche), 0 = keiner
  void onBmsReportNotify(const uint8_t* data, size_t length);
  void onGasNotify(const uint8_t* data, size_t length);
  bool writeCalibration(const BleCalibration& calibration);
  bool sendCommand(const uint8_t* data, size_t length);
  bool updateSensor(File& package, void (*progress)(uint32_t, uint32_t));
  const char* otaFailure() const { return otaFailure_; }
  uint32_t otaSent() const { return otaSent_; }
  uint32_t otaSensorReceived() const { return otaSensorReceived_; }
  uint8_t otaSensorError() const { return otaSensorError_; }

  // Kopplung (thread-safe aus Web-/UI-Thread aufrufbar):
  struct Found { String mac; String name; int rssi; };
  void requestScan(uint32_t seconds = 5);        // Suche anstossen
  bool scanBusy() const { return scanBusy_; }    // laeuft gerade ein Scan?
  size_t copyScanResults(Found* out, size_t max);
  void requestSelect(const String& mac);         // MAC merken und neu verbinden

  // Manuelle BMS/Victron-Geraetesuche am Sensor (thread-safe aus Web-/UI-Thread):
  void requestDeviceScan(uint8_t role);
  void requestDeviceSelect(uint8_t role, const uint8_t mac[6]);
  void requestDeviceClear(uint8_t role);
  bool copyDeviceScan(BleScanReport& out);       // true, wenn je gelesen

  // --- DS18B20-Zuordnung ----------------------------------------------------
  // Der Sensor meldet die gefundenen OneWire-Fuehler samt Messwert ueber
  // dieselbe Charakteristik wie die BLE-Suche; die beiden Berichte sind an
  // ihrer Laenge und am kind-Feld zu unterscheiden.
  void requestRomList();                          // Liste anfordern
  bool copyRomList(BleRomReport& out);            // true, wenn je gelesen
  void requestDs18b20Assign(uint8_t rolle, const uint8_t rom[8]);

  // --- Gaswaage -------------------------------------------------------------
  void requestGasCalibrate(float referenzKg);     // bekanntes Gewicht liegt auf

  void onConnect(NimBLEClient* client) override;
  void onDisconnect(NimBLEClient* client, int reason) override;  // NimBLE 2.x: +reason
  // Kopplung ohne Passkey (Just Works) mit Bonding. Siehe BleLink.h.
  void onAuthenticationComplete(NimBLEConnInfo& connInfo) override;

  void onTelemetryNotify(const uint8_t* data, size_t length);

 private:
  bool connectTo(const NimBLEAdvertisedDevice* device);  // NimBLE 2.x: const-Pointer
  void performScan(uint32_t seconds);  // nur aus tick() (Sensor-Task)

  static constexpr size_t kMaxFound = 8;
  struct FoundRaw { char mac[18]; char name[24]; int rssi; };  // POD fuer Spinlock

  void processDeviceScan();  // BMS/Victron-Requests + Report-Poll (nur Sensor-Task)

  NimBLEClient* client_ = nullptr;
  NimBLERemoteCharacteristic* calibrationChar_ = nullptr;
  NimBLERemoteCharacteristic* commandChar_ = nullptr;
  NimBLERemoteCharacteristic* scanChar_ = nullptr;
  NimBLERemoteCharacteristic* otaDataChar_ = nullptr;
  NimBLERemoteCharacteristic* otaStatusChar_ = nullptr;
  NimBLERemoteCharacteristic* gasChar_ = nullptr;
  BleGasReport gasReport_{};
  NimBLERemoteCharacteristic* co2Char_ = nullptr;
  BleCo2 co2_{};
  bool haveCo2_ = false;                 // schuetzt mux_
  NimBLERemoteCharacteristic* bmsReportChar_ = nullptr;
  char bmsReport_[512] = "";
  size_t bmsReportLen_ = 0;               // schuetzt mux_
  volatile bool bmsReportReadPending_ = false;   // Benachrichtigung kommt gekuerzt (MTU): ganzen Bericht nachlesen
  bool haveGas_ = false;                 // neuer, noch nicht abgeholter Bericht; schuetzt mux_
  bool readOtaStatus(OtaBleStatus& out);
  const char* otaFailure_ = "";  // Stringliteral, bis zum naechsten Versuch gueltig
  volatile uint32_t otaSent_ = 0;
  volatile uint32_t otaSensorReceived_ = 0;
  volatile uint8_t otaSensorError_ = 0;

  char targetMac_[18] = "";  // nur der Sensor-Task liest/schreibt dies in tick()
  size_t targetLen_ = 0;

  void invalidateTelemetry();  // Cache verwerfen (Disconnect / Sensorwechsel)

  volatile bool connected_ = false;
  volatile uint32_t disconnects_ = 0;   // Verbindungsabbrueche seit dem Start
  volatile bool encrypted_ = false;     // laeuft die Verbindung verschluesselt?
  uint8_t pairFails_ = 0;               // aufeinanderfolgende Kopplungsfehler
  bool haveTelemetry_ = false;  // ein NEUES, noch nicht abgeholtes Paket liegt vor
  BleTelemetry telemetry_{};
  portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;  // schuetzt telemetry_
  uint32_t lastAttemptAt_ = 0;
  uint8_t scanBackoffIdx_ = 0;   // waechst, solange kein Sensor gefunden wird

  // Kopplungs-Zustand
  portMUX_TYPE scanMux_ = portMUX_INITIALIZER_UNLOCKED;  // schuetzt foundRaw_/foundCount_
  FoundRaw foundRaw_[kMaxFound]{};
  volatile size_t foundCount_ = 0;
  volatile bool scanBusy_ = false;
  volatile bool scanRequested_ = false;
  volatile uint32_t pendingScanSeconds_ = 5;
  volatile bool selectRequested_ = false;
  portMUX_TYPE selMux_ = portMUX_INITIALIZER_UNLOCKED;  // schuetzt pendingSelectMac_
  char pendingSelectMac_[18] = "";

  // Manuelle BMS/Victron-Geraetesuche
  portMUX_TYPE devScanMux_ = portMUX_INITIALIZER_UNLOCKED;  // schuetzt devScanReport_
  BleScanReport devScanReport_{};
  BleRomReport romReport_{};
  volatile bool romValid_ = false;
  volatile bool romAssignReq_ = false;
  uint8_t romAssignRole_ = 0;
  uint8_t romAssignRom_[8]{};
  volatile bool gasCalReq_ = false;
  float gasCalKg_ = 0;
  volatile bool devScanValid_ = false;
  uint32_t devScanWatchUntil_ = 0;
  uint32_t lastDevScanReadAt_ = 0;
  portMUX_TYPE devReqMux_ = portMUX_INITIALIZER_UNLOCKED;   // schuetzt devSelectMac_
  volatile bool devScanReq_ = false;   uint8_t devScanReqRole_ = 0;
  volatile bool devSelectReq_ = false; uint8_t devSelectRole_ = 0; uint8_t devSelectMac_[6]{};
  volatile bool devClearReq_ = false;  uint8_t devClearRole_ = 0;
};
