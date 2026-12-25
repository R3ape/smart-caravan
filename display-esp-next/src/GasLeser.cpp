#include "GasLeser.h"

#include <string>

namespace {

// "aa:bb:cc:dd:ee:ff" -> 6 Byte.
bool macAusText(const char* text, uint8_t out[6]) {
  if (!text) return false;
  unsigned v[6];
  if (sscanf(text, "%x:%x:%x:%x:%x:%x", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6) return false;
  for (int i = 0; i < 6; ++i) { if (v[i] > 255) return false; out[i] = static_cast<uint8_t>(v[i]); }
  return true;
}

bool nameIsSenso4s(const NimBLEAdvertisedDevice* d) {
  return d->haveName() && strcasecmp(d->getName().c_str(), "SENSO4S") == 0;
}

// Wie am Sensor-ESP (Senso4sClient::looksLikeSenso4s): Name, Dienst oder ein Rundruf, der
// sich als Senso4s dekodieren laesst.
bool sieht_aus_wie_senso4s(const NimBLEAdvertisedDevice* d) {
  if (nameIsSenso4s(d)) return true;
  static const NimBLEUUID kDienst("00007081-a20b-4d4d-a4de-7f071dbbc1d8");
  if (d->isAdvertisingService(NimBLEUUID(static_cast<uint16_t>(0x7081))) || d->isAdvertisingService(kDienst))
    return true;
  if (!d->haveManufacturerData()) return false;
  const std::string m = d->getManufacturerData();
  uint8_t addr[6];
  senso4s::Reading r;
  return macAusText(d->getAddress().toString().c_str(), addr) &&
         senso4s::decode(reinterpret_cast<const uint8_t*>(m.data()), m.size(), addr, false, r) == senso4s::Result::Ok;
}

bool sieht_aus_wie_mopeka(const NimBLEAdvertisedDevice* d) {
  if (!d->haveManufacturerData()) return false;
  const std::string m = d->getManufacturerData();
  mopeka::Reading r;
  return mopeka::decode(reinterpret_cast<const uint8_t*>(m.data()), m.size(), r) == mopeka::Result::Ok;
}

}  // namespace

void GasLeser::setTarget(uint8_t role, const uint8_t mac[6]) {
  portENTER_CRITICAL(&mux_);
  if (role == BLE_DEV_MOPEKA) mopeka_.setTarget(mac);
  else if (role == BLE_DEV_SENSO4S) senso4s_.setTarget(mac);
  portEXIT_CRITICAL(&mux_);
}

void GasLeser::reset() {
  portENTER_CRITICAL(&mux_);
  mopeka_.reset();
  uint8_t ziel[6];
  memcpy(ziel, senso4s_.target(), 6);
  senso4s_.setTarget(ziel);   // vergisst den gehoerten Wert, behaelt den Sensor
  portEXIT_CRITICAL(&mux_);
}

void GasLeser::requestScan(uint8_t role) {
  scanRole_ = role;
  scanReq_ = true;
}

bool GasLeser::copyScan(BleScanReport& out) {
  portENTER_CRITICAL(&mux_);
  out = scanReport_;
  const bool bekannt = scanKnown_;
  portEXIT_CRITICAL(&mux_);
  return bekannt;
}

bool GasLeser::mopekaHoehe(float& mm) {
  mopeka::State::Snapshot s;
  portENTER_CRITICAL(&mux_);
  s = mopeka_.snapshot(millis());
  portEXIT_CRITICAL(&mux_);
  if (!s.valid || !isfinite(s.heightMm)) return false;
  mm = s.heightMm;
  return true;
}

bool GasLeser::buildReport(uint8_t quelle, const gasbericht::Kalibrierung& kal, float senso4sGasKg, BleGasReport& out) {
  const uint32_t jetzt = millis();
  if (quelle == GAS_SRC_MOPEKA) {
    mopeka::State::Snapshot s;
    bool zugeordnet;
    portENTER_CRITICAL(&mux_);
    zugeordnet = mopeka_.hasTarget();
    s = mopeka_.snapshot(jetzt);
    portEXIT_CRITICAL(&mux_);
    gasbericht::mopeka(s, zugeordnet, kal, out);
    return true;
  }
  if (quelle == GAS_SRC_SENSO4S) {
    senso4s::State::Snapshot s;
    bool zugeordnet;
    portENTER_CRITICAL(&mux_);
    zugeordnet = senso4s_.hasTarget();
    s = senso4s_.snapshot(jetzt);
    portEXIT_CRITICAL(&mux_);
    gasbericht::senso4s(s, zugeordnet, senso4sGasKg, out);
    return true;
  }
  return false;
}

// Ein Mithoer-Fenster: kurz passiv scannen und die Rundrufe des gewaehlten Sensors auswerten.
void GasLeser::mithoeren(uint8_t quelle) {
  uint8_t ziel[6];
  bool hatZiel;
  portENTER_CRITICAL(&mux_);
  if (quelle == GAS_SRC_MOPEKA) { memcpy(ziel, mopeka_.target(), 6); hatZiel = mopeka_.hasTarget(); }
  else                          { memcpy(ziel, senso4s_.target(), 6); hatZiel = senso4s_.hasTarget(); }
  portEXIT_CRITICAL(&mux_);
  if (!hatZiel) return;

  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setActiveScan(false);   // beide senden im Rundruf, Nachfragen waere unnoetige Funklast
  scan->setInterval(100);
  scan->setWindow(60);
  NimBLEScanResults ergebnis = scan->getResults(kScanMs, false);   // blockiert nur diesen Task
  for (int i = 0; i < ergebnis.getCount(); ++i) {
    const NimBLEAdvertisedDevice* d = ergebnis.getDevice(i);
    if (!d || !d->haveManufacturerData()) continue;
    uint8_t mac[6];
    if (!macAusText(d->getAddress().toString().c_str(), mac) || memcmp(mac, ziel, 6) != 0) continue;
    const std::string m = d->getManufacturerData();
    const int8_t rssi = d->getRSSI();
    const uint8_t* daten = reinterpret_cast<const uint8_t*>(m.data());
    if (quelle == GAS_SRC_MOPEKA) {
      if (m.size() != mopeka::kMessageLength) continue;
      portENTER_CRITICAL(&mux_);
      mopeka_.feed(mac, daten, m.size(), rssi, millis());
      portEXIT_CRITICAL(&mux_);
    } else {
      senso4s::Reading r;
      if (senso4s::decode(daten, m.size(), mac, nameIsSenso4s(d), r) != senso4s::Result::Ok) continue;
      portENTER_CRITICAL(&mux_);
      senso4s_.feed(r, rssi, millis());
      portEXIT_CRITICAL(&mux_);
    }
  }
  scan->clearResults();
}

// Suche fuer die Auswahlliste: etwas laenger und aktiv, damit auch Namen ankommen.
void GasLeser::kandidatenSuche() {
  const uint8_t role = scanRole_;
  BleScanReport r;
  memset(&r, 0, sizeof(r));
  r.version = CARAVAN_BLE_VERSION;
  r.kind = SCAN_KIND_BLE;
  r.scanning = 1;
  portENTER_CRITICAL(&mux_);
  memcpy(r.selectedGas, role == BLE_DEV_MOPEKA ? mopeka_.target() : senso4s_.target(), 6);
  scanReport_ = r;
  scanKnown_ = true;
  portEXIT_CRITICAL(&mux_);

  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setActiveScan(true);
  scan->setInterval(60);
  scan->setWindow(45);
  NimBLEScanResults ergebnis = scan->getResults(6000, false);
  const uint8_t maxEintraege = sizeof(r.entries) / sizeof(r.entries[0]);
  for (int i = 0; i < ergebnis.getCount() && r.count < maxEintraege; ++i) {
    const NimBLEAdvertisedDevice* d = ergebnis.getDevice(i);
    if (!d) continue;
    const bool passt = role == BLE_DEV_SENSO4S ? sieht_aus_wie_senso4s(d) : sieht_aus_wie_mopeka(d);
    if (!passt) continue;
    BleScanEntry& e = r.entries[r.count];
    if (!macAusText(d->getAddress().toString().c_str(), e.mac)) continue;
    e.rssi = d->getRSSI();
    e.role = role;
    const std::string name = d->haveName() ? d->getName() : std::string();
    snprintf(e.name, sizeof(e.name), "%s", !name.empty() ? name.c_str() : role == BLE_DEV_SENSO4S ? "Senso4s" : "Mopeka");
    ++r.count;
  }
  scan->clearResults();
  r.scanning = 0;
  portENTER_CRITICAL(&mux_);
  scanReport_ = r;
  portEXIT_CRITICAL(&mux_);
}

void GasLeser::tick(bool aktiv, uint8_t quelle) {
  if (scanReq_) {                    // Auswahlliste geht vor, auch ohne gewaehlte Quelle
    scanReq_ = false;
    kandidatenSuche();
    letzterStart_ = millis();
    return;
  }
  if (!aktiv) return;
  const uint32_t jetzt = millis();
  if (letzterStart_ && jetzt - letzterStart_ < kPeriodeMs) return;
  letzterStart_ = jetzt;
  mithoeren(quelle);
}
