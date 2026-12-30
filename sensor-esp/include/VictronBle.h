#pragma once

#include <NimBLEDevice.h>
#include "Types.h"

class VictronBle {
 public:
  void begin();
  void tick();
  void onAdvertisement(NimBLEAdvertisedDevice* device);
  bool setKey(const String& hex);
  void setAddress(const String& address) { address_ = address; }
  bool keyConfigured() const { return keyValid_; }
  const String& address() const { return address_; }
  // onAdvertisement() laeuft im BLE-Host-Task und schreibt data_/status,
  // waehrend der Haupttask sie fuer die Telemetrie liest -> Snapshot.
  void snapshot(SolarData& data, SensorStatus& st) const;
  SensorStatus status;

 private:
  mutable portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  uint8_t key_[16]{};
  bool keyValid_ = false;
  String keyText_;
  String address_;
  SolarData data_;
  uint32_t heard_ = 0, valid_ = 0, lastHeardAt_ = 0, lastLogAt_ = 0;   // Zaehler fuer das Protokoll (USB)
  int lastRssi_ = 0;

  bool parseKey(const char* hex);
  bool decryptSolar(const uint8_t* record, size_t length);
  static uint16_t le16(const uint8_t* value);
  static int16_t signedLe16(const uint8_t* value);
  static const char* stateName(uint8_t value);
};
