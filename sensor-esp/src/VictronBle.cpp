#include "VictronBle.h"
#include "BleLink.h"
#include "VictronRecord.h"

#include <mbedtls/aes.h>
#include <string>
#include "Config.h"

namespace {
int hexValue(char value) {
  if (value >= '0' && value <= '9') return value - '0';
  if (value >= 'a' && value <= 'f') return value - 'a' + 10;
  if (value >= 'A' && value <= 'F') return value - 'A' + 10;
  return -1;
}
}

void VictronBle::begin() {
  if (!config::solar::BLE_ENABLED) { status.fail("Victron BLE disabled"); return; }
  if (!keyText_.length()) keyText_ = VICTRON_BLE_KEY;
  if (!address_.length()) address_ = VICTRON_BLE_ADDRESS;
  keyValid_ = parseKey(keyText_.c_str());
  status.fail(keyValid_ ? "waiting for Victron BLE advertisement" : "Victron BLE key missing",
              keyValid_ ? SOLAR_DIAG_NOT_SEEN : SOLAR_DIAG_KEY_MISSING);
}

void VictronBle::snapshot(SolarData& data, SensorStatus& st) const {
  portENTER_CRITICAL(&mux_);
  data = data_;
  st = status;
  portEXIT_CRITICAL(&mux_);
}

void VictronBle::tick() {
  if (status.updatedAt && status.ageMs() > config::solar::BLE_OFFLINE_MS) status.fail("Victron BLE timeout", SOLAR_DIAG_TIMEOUT);
  if (address_.length() && millis() - lastLogAt_ >= 20000) {   // fuer die Fehlersuche per USB
    lastLogAt_ = millis();
    Serial.printf("Victron BLE: %lu Pakete gehoert, %lu gueltig, letztes vor %lu s, RSSI %d, Status: %s\n",
                  (unsigned long)heard_, (unsigned long)valid_,
                  heard_ ? (unsigned long)((millis() - lastHeardAt_) / 1000) : 0UL, lastRssi_, status.error);
  }
}

bool VictronBle::parseKey(const char* hex) {
  if (!hex) return false;
  uint8_t parsed = 0;
  int high = -1;
  for (size_t i = 0; hex[i] && parsed < sizeof(key_); ++i) {
    const int value = hexValue(hex[i]);
    if (value < 0) {
      if (hex[i] == ':' || hex[i] == '-' || hex[i] == ' ') continue;
      return false;
    }
    if (high < 0) high = value;
    else { key_[parsed++] = static_cast<uint8_t>((high << 4) | value); high = -1; }
  }
  return parsed == sizeof(key_) && high < 0;
}

bool VictronBle::setKey(const String& hex) {
  keyText_ = hex;
  keyValid_ = parseKey(keyText_.c_str());
  status.fail(keyValid_ ? "waiting for Victron BLE advertisement" : "Victron BLE key invalid",
              keyValid_ ? SOLAR_DIAG_NOT_SEEN : SOLAR_DIAG_KEY_INVALID);
  return keyValid_;
}

uint16_t VictronBle::le16(const uint8_t* value) {
  return static_cast<uint16_t>(value[0]) | (static_cast<uint16_t>(value[1]) << 8);
}

int16_t VictronBle::signedLe16(const uint8_t* value) {
  return static_cast<int16_t>(le16(value));
}

const char* VictronBle::stateName(uint8_t value) {
  switch (value) {
    case 0: return "OFF";
    case 2: return "FAULT";
    case 3: return "BULK";
    case 4: return "ABSORPTION";
    case 5: return "FLOAT";
    case 6: return "STORAGE";
    case 7: return "EQUALIZE";
    case 245: return "STARTING";
    default: return "UNKNOWN";
  }
}

void VictronBle::onAdvertisement(NimBLEAdvertisedDevice* device) {
  if (!config::solar::BLE_ENABLED || !device || !device->haveManufacturerData()) return;
  // Manuelle Kopplung: nur noch zur gespeicherten Adresse (kein "erstes Victron").
  const String configuredAddress = address_;
  const String address = device->getAddress().toString().c_str();
  if (!configuredAddress.length() || !address.equalsIgnoreCase(configuredAddress)) return;

  ++heard_; lastHeardAt_ = millis(); lastRssi_ = device->getRSSI();
  const std::string manufacturer = device->getManufacturerData();
  const uint8_t* bytes = reinterpret_cast<const uint8_t*>(manufacturer.data());
  size_t length = manufacturer.size();
  // NimBLE normally includes Victron's Bluetooth company identifier 0x02E1.
  if (length >= 2 && bytes[0] == 0xE1 && bytes[1] == 0x02) { bytes += 2; length -= 2; }
  // Ein fehlerhafter oder fremder Datensatz darf ein Geraet, das gerade noch gueltige Werte lieferte, nicht sofort
  // "offline" setzen (das Display blendete sonst die Solarwerte aus). Nur der Zeitablauf in tick() tut das.
  auto weicherFehler = [this](const char* text, uint8_t code) { if (!status.online) status.fail(text, code); };
  if (!victronIsSolarRecord(bytes, length)) {
    // Adresse stimmt, aber kein Solarregler-Datensatz: Victron mischt verschiedene Rundrufe.
    weicherFehler("Victron found; record is not a solar charger", SOLAR_DIAG_UNSUPPORTED);
    return;
  }
  if (!keyValid_) { weicherFehler("Victron found; Instant Readout key missing", SOLAR_DIAG_KEY_MISSING); return; }
  if (bytes[7] != key_[0]) { weicherFehler("Victron BLE key does not match", SOLAR_DIAG_KEY_MISMATCH); return; }
  decryptSolar(bytes + 4, length - 4);
}

bool VictronBle::decryptSolar(const uint8_t* record, size_t length) {
  // Record: type, 16-bit nonce, first key byte, then up to 16 encrypted bytes.
  if (length < 14 || record[0] != 0x01) return false;
  const size_t encryptedLength = min(static_cast<size_t>(16), length - 4);
  uint8_t nonceCounter[16]{};
  nonceCounter[0] = record[1];
  nonceCounter[1] = record[2];
  uint8_t streamBlock[16]{};
  uint8_t clear[16]{};
  size_t offset = 0;
  mbedtls_aes_context aes;
  mbedtls_aes_init(&aes);
  const int keyResult = mbedtls_aes_setkey_enc(&aes, key_, 128);
  const int cryptResult = keyResult == 0
    ? mbedtls_aes_crypt_ctr(&aes, encryptedLength, &offset, nonceCounter, streamBlock, record + 4, clear)
    : keyResult;
  mbedtls_aes_free(&aes);
  if (cryptResult != 0 || encryptedLength < 10) { if (!status.online) status.fail("Victron BLE decrypt failed", SOLAR_DIAG_DECRYPT_FAILED); return false; }

  const uint16_t voltageRaw = le16(clear + 2);
  const int16_t currentRaw = signedLe16(clear + 4);
  const uint16_t powerRaw = le16(clear + 8);
  if (voltageRaw == 0x7FFF || currentRaw == 0x7FFF || powerRaw == 0xFFFF) {
    if (!status.online) status.fail("Victron BLE values unavailable", SOLAR_DIAG_NO_VALUES);
    return false;
  }
  portENTER_CRITICAL(&mux_);
  data_.state = stateName(clear[0]);
  data_.batteryVoltage = voltageRaw * 0.01F;
  data_.current = currentRaw * 0.1F;
  data_.power = static_cast<float>(powerRaw);
  data_.pvVoltage = NAN;  // Not part of the Solar Charger Instant Readout record.
  status.success();
  ++valid_;
  portEXIT_CRITICAL(&mux_);
  return true;
}
