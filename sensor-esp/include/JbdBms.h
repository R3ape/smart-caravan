#pragma once

#include <NimBLEDevice.h>
#include "Types.h"

class JbdBms : public NimBLEClientCallbacks {
 public:
  void begin();
  void tick();
  // Der Scan gehoert nicht mehr hierher: App betreibt ihn als gemeinsame
  // Infrastruktur und reicht jedes Advertisement hier herein. Vorher hing der
  // Victron-Empfang am BMS-Ablauf - ein deaktiviertes BMS legte ihn mit still.
  void onAdvertisement(NimBLEAdvertisedDevice* device);
  bool wantsScan() const;   // sucht dieses Modul gerade sein Geraet?
  // Manuelle Kopplung: nur zu dieser gespeicherten MAC verbinden (leer = keine).
  void setTargetAddress(const String& mac);
  const String& targetAddress() const { return targetAddress_; }
  void setSuspended(bool s) { suspended_ = s; }  // waehrend manueller Suche
  // Snapshot statt Referenz: receive() laeuft im BLE-Host-Task und schreibt
  // data_/status, waehrend der Haupttask sie fuer die Telemetrie liest. Ohne
  // Schutz konnte ein halb geschriebener Datensatz gelesen werden.
  void snapshot(BatteryData& data, SensorStatus& st) const;
  SensorStatus status;
  void onConnect(NimBLEClient* client) override;
  void onDisconnect(NimBLEClient* client) override;

 private:
  NimBLEClient* client_ = nullptr;
  NimBLERemoteCharacteristic* command_ = nullptr;
  NimBLERemoteCharacteristic* notify_ = nullptr;
  // Fester Puffer statt Arduino-String: candidateAddress_ wird aus dem
  // BLE-Host-Task geschrieben und im Haupttask gelesen. Ein String haette dabei
  // Heap-Operationen aus zwei Tasks gleichzeitig ausgeloest.
  mutable portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  char candidateAddress_[18] = "";
  String targetAddress_;              // nur Haupttask (setTargetAddress/tick)
  volatile bool suspended_ = false;   // manuelle Suche aktiv -> nicht auto-scannen
  uint8_t frame_[256]{};
  size_t frameLength_ = 0;
  uint32_t lastActionAt_ = 0, lastPollAt_ = 0;
  bool requestCellsNext_ = false;
  // Reconnect-Bremse: ein erreichbares, aber ungeeignetes Geraet (falsche
  // UUIDs, Subscribe schlaegt fehl) darf keine Dauerschleife ausloesen.
  uint8_t connectFails_ = 0;
  uint32_t connectBlockedUntil_ = 0;
  BatteryData data_;
  void connectCandidate();
  void noteConnectFailure(const char* grund);
  void request(uint8_t command);
  void receive(const uint8_t* bytes, size_t length);
  void parseFrames();
  void parseFrame(const uint8_t* frame, size_t length);
  static void notifyCallback(NimBLERemoteCharacteristic* characteristic, uint8_t* data, size_t length, bool isNotify);
  static uint16_t be16(const uint8_t* value);
  static int16_t signed16(const uint8_t* value);
  static uint16_t checksum(const uint8_t* data, size_t length);
};
