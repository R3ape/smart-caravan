#include "SensorLink.h"
#include "OtaTransfer.h"
#include <algorithm>

namespace {
SensorLink* activeLink = nullptr;
const NimBLEUUID kServiceUuid(CARAVAN_SVC_UUID);
const NimBLEUUID kTelemetryUuid(CARAVAN_CHR_TELEMETRY);
const NimBLEUUID kCalibrationUuid(CARAVAN_CHR_CALIBRATION);
const NimBLEUUID kCommandUuid(CARAVAN_CHR_COMMAND);
const NimBLEUUID kScanUuid(CARAVAN_CHR_SCAN);
const NimBLEUUID kOtaDataUuid(CARAVAN_CHR_OTA_DATA);
const NimBLEUUID kOtaStatusUuid(CARAVAN_CHR_OTA_STATUS);
const NimBLEUUID kGasUuid(CARAVAN_CHR_GAS);
const NimBLEUUID kCo2Uuid(CARAVAN_CHR_CO2);
const NimBLEUUID kBmsReportUuid(CARAVAN_CHR_BMSREPORT);

void telemetryNotifyCb(NimBLERemoteCharacteristic*, uint8_t* data, size_t length, bool) {
  if (activeLink) activeLink->onTelemetryNotify(data, length);
}
void co2NotifyCb(NimBLERemoteCharacteristic*, uint8_t* data, size_t length, bool) {
  if (activeLink) activeLink->onCo2Notify(data, length);
}
void gasNotifyCb(NimBLERemoteCharacteristic*, uint8_t* data, size_t length, bool) {
  if (activeLink) activeLink->onGasNotify(data, length);
}
void bmsReportNotifyCb(NimBLERemoteCharacteristic*, uint8_t* data, size_t length, bool) {
  if (activeLink) activeLink->onBmsReportNotify(data, length);
}
}  // namespace

void SensorLink::begin(const String& storedMac) {
  activeLink = this;
  strncpy(targetMac_, storedMac.c_str(), sizeof(targetMac_) - 1);
  targetMac_[sizeof(targetMac_) - 1] = '\0';
  targetLen_ = strlen(targetMac_);
  NimBLEDevice::init("CaravanDisplay");
  // 185 statt der 23 Byte Vorgabe: die Telemetriestruktur ist 180 Byte gross
  // (siehe BleTelemetry in BleLink.h) und soll in EIN Notify passen.
  NimBLEDevice::setMTU(185);
  // Kopplung ohne Passkey (Just Works) mit Bonding und LE Secure Connections,
  // siehe BleLink.h. Der Sensor nimmt ein neues Display nur an, solange er noch
  // nirgends gekoppelt ist oder nach einem Druck auf seine BOOT-Taste.
  NimBLEDevice::setSecurityAuth(true /*bonding*/, false /*mitm*/, true /*sc*/);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
}

// connected_ wird hier ABSICHTLICH nicht gesetzt: der Callback feuert schon
// waehrend client_->connect(), also bevor Service und Charakteristiken bekannt
// sind. Wer in diesem Fenster connected_ sah, griff auf noch nicht (oder noch
// alt) gesetzte Zeiger zu. Gesetzt wird erst am Ende von connectTo().
void SensorLink::onConnect(NimBLEClient*) {}

void SensorLink::onAuthenticationComplete(NimBLEConnInfo& connInfo) {
  encrypted_ = connInfo.isEncrypted();
  if (encrypted_) {
    pairFails_ = 0;
    Serial.printf("BLE gekoppelt: verschluesselt=%d bonded=%d\n",
                  connInfo.isEncrypted(), connInfo.isBonded());
    return;
  }
  // Fehlgeschlagen. Haeufen sich die Fehler, ist die gespeicherte Bindung
  // vermutlich halbseitig kaputt (eine Seite hat sie, die andere nicht) -
  // dann werfen wir unsere weg. Der Sensor tut dasselbe, siehe App.cpp.
  ++pairFails_;
  Serial.printf("BLE-Kopplung fehlgeschlagen (%u von %u)\n",
                pairFails_, (unsigned)CARAVAN_BLE_MAX_PAIR_FAILS);
  if (pairFails_ >= CARAVAN_BLE_MAX_PAIR_FAILS) {
    pairFails_ = 0;
    Serial.println("Gespeicherte BLE-Bindungen werden verworfen (Selbstheilung)");
    NimBLEDevice::deleteAllBonds();
  }
}
void SensorLink::onDisconnect(NimBLEClient*, int) {
  if (connected_) ++disconnects_;   // nur echte Abbrueche zaehlen
  connected_ = false;
  encrypted_ = false;
  // Die Remote-Charakteristiken gehoeren dem getrennten Client und sind ab
  // jetzt ungueltig. Ohne Nullen blieben sie als Zeiger auf Freigegebenes
  // stehen - und ein Disconnect zwischen Pruefung und writeValue() haette
  // darauf zugegriffen.
  calibrationChar_ = nullptr;
  commandChar_ = nullptr;
  scanChar_ = nullptr;
  bmsReportChar_ = nullptr;
  co2Char_ = nullptr;
  otaDataChar_ = nullptr;
  otaStatusChar_ = nullptr;
  // Getrennt = der zwischengespeicherte Stand gehoert zu einer beendeten
  // Verbindung. Sonst wuerde er nach dem Reconnect (womoeglich zu einem ANDEREN
  // Sensor) als frisches Paket durchgereicht.
  invalidateTelemetry();
}

void SensorLink::invalidateTelemetry() {
  portENTER_CRITICAL(&mux_);
  haveTelemetry_ = false;
  haveGas_ = false;
  haveCo2_ = false;
  portEXIT_CRITICAL(&mux_);
}

void SensorLink::onCo2Notify(const uint8_t* data, size_t length) {
  if (length != sizeof(BleCo2) || data[0] != CARAVAN_BLE_VERSION) return;
  portENTER_CRITICAL(&mux_);
  memcpy(&co2_, data, sizeof(co2_));
  haveCo2_ = true;
  portEXIT_CRITICAL(&mux_);
}

bool SensorLink::copyCo2(BleCo2& out) {
  portENTER_CRITICAL(&mux_);
  const bool have = haveCo2_;
  if (have) { out = co2_; haveCo2_ = false; }
  portEXIT_CRITICAL(&mux_);
  return have;
}

void SensorLink::onGasNotify(const uint8_t* data, size_t length) {
  // Laenge UND Fassung pruefen: ein Bericht in fremder Form wird nicht gelesen.
  if (length != sizeof(BleGasReport) || data[0] != CARAVAN_BLE_VERSION) return;
  portENTER_CRITICAL(&mux_);
  memcpy(&gasReport_, data, sizeof(gasReport_));
  haveGas_ = true;
  portEXIT_CRITICAL(&mux_);
}

void SensorLink::onBmsReportNotify(const uint8_t* data, size_t length) {
  if (!data || length == 0) return;
  bmsReportReadPending_ = true;   // eine Benachrichtigung traegt nur MTU-3 Byte, der Bericht ist laenger
  const size_t n = length < sizeof(bmsReport_) - 1 ? length : sizeof(bmsReport_) - 1;
  portENTER_CRITICAL(&mux_);
  memcpy(bmsReport_, data, n); bmsReport_[n] = '\0'; bmsReportLen_ = n;
  portEXIT_CRITICAL(&mux_);
}

size_t SensorLink::copyBmsReport(char* out, size_t cap) {
  if (!out || cap == 0) return 0;
  portENTER_CRITICAL(&mux_);
  const size_t n = bmsReportLen_ < cap - 1 ? bmsReportLen_ : cap - 1;
  memcpy(out, bmsReport_, n); out[n] = '\0';
  portEXIT_CRITICAL(&mux_);
  return n;
}

bool SensorLink::copyGas(BleGasReport& out) {
  portENTER_CRITICAL(&mux_);
  const bool have = haveGas_;
  if (have) { out = gasReport_; haveGas_ = false; }
  portEXIT_CRITICAL(&mux_);
  return have;
}

void SensorLink::onTelemetryNotify(const uint8_t* data, size_t length) {
  if (length != sizeof(BleTelemetry)) return;
  portENTER_CRITICAL(&mux_);
  memcpy(&telemetry_, data, sizeof(telemetry_));
  haveTelemetry_ = true;   // NEUES, noch nicht abgeholtes Paket
  portEXIT_CRITICAL(&mux_);
}

// Liefert nur ein Paket, das seit dem letzten Aufruf NEU eingetroffen ist, und
// verbraucht es dabei. Vorher blieb haveTelemetry_ dauerhaft gesetzt: der
// sensorTask holte alle 500 ms denselben Cache und stempelte ihn in
// mergeBleTelemetry mit lastSensorMs = millis(). Ein stummer Sensor bei
// stehender BLE-Verbindung galt dadurch beliebig lange als "Online, age 0 ms".
bool SensorLink::copyTelemetry(BleTelemetry& out) {
  portENTER_CRITICAL(&mux_);
  const bool have = haveTelemetry_;
  if (have) { out = telemetry_; haveTelemetry_ = false; }
  portEXIT_CRITICAL(&mux_);
  return have;
}

bool SensorLink::copyCalibration(BleCalibration& out) {
  if (!connected_ || !calibrationChar_) return false;
  NimBLEAttValue value = calibrationChar_->readValue();
  if (value.length() != sizeof(BleCalibration)) return false;
  memcpy(&out, value.data(), sizeof(BleCalibration));
  return true;
}

bool SensorLink::writeCalibration(const BleCalibration& calibration) {
  if (!connected_ || !calibrationChar_) return false;
  return calibrationChar_->writeValue(reinterpret_cast<const uint8_t*>(&calibration), sizeof(calibration), true);
}

bool SensorLink::sendCommand(const uint8_t* data, size_t length) {
  if (!connected_ || !commandChar_) return false;
  return commandChar_->writeValue(data, length, true);
}

bool SensorLink::readOtaStatus(OtaBleStatus& out) {
  if (!connected_ || !encrypted_ || !otaStatusChar_) return false;
  const NimBLEAttValue value = otaStatusChar_->readValue();
  if (value.length() != sizeof(out)) return false;
  memcpy(&out, value.data(), sizeof(out));
  return true;
}

bool SensorLink::updateSensor(File& package, void (*progress)(uint32_t, uint32_t)) {
  otaFailure_ = "";
  otaSent_ = 0;
  otaSensorReceived_ = 0;
  otaSensorError_ = 0;
  auto fail = [&](const char* reason) -> bool { otaFailure_ = reason; return false; };
  if (!connected_ || !encrypted_ || !otaDataChar_ || !otaStatusChar_)
    return fail("BLE-Sensor nicht sicher verbunden");
  OtaHeader header;
  if (!package.seek(0) || package.readBytes(reinterpret_cast<char*>(&header), sizeof(header)) != sizeof(header) ||
      !otaHeaderValid(header, "SENS", 0x1E0000) ||
      package.size() != sizeof(header) + header.imageSize)
    return fail("Sensor-Paket ungueltig");
  // Einzelne GATT-Reads koennen bei parallelem WLAN/BLE-Betrieb fehlschlagen.
  // Ein Status-Read darf den minutenlangen Transfer nicht sofort verwerfen.
  // Datenpakete selbst werden NICHT blind wiederholt: Falls ein Write trotz
  // negativer Rueckgabe ankam, wuerde ein Duplikat das Image beschaedigen.
  auto expectStatus = [&](uint8_t phase, uint32_t received, const char* reason) -> bool {
    for (uint8_t attempt = 0; attempt < 3; ++attempt) {
      if (!connected_ || !otaStatusChar_) return fail("BLE-Verbindung abgebrochen");
      OtaBleStatus reply{};
      if (readOtaStatus(reply)) {
        otaSensorReceived_ = reply.received;
        otaSensorError_ = reply.error;
        if (reply.phase == 4) return fail("Sensor meldet OTA-Fehler");
        if (reply.phase == phase && reply.received == received &&
            (phase == 1 || reply.expected == header.imageSize)) return true;
      }
      if (attempt < 2) delay(150);
    }
    return fail(reason);
  };
  // Waehrend der Uebertragung ein kurzes Verbindungsintervall und die lange Paketlaenge
  // anfordern; danach wieder auf die normalen Werte zurueck (siehe Aufraeumen unten).
  if (client_) { client_->setDataLen(251); client_->updateConnParams(12, 24, 0, 300); }
  auto aufraeumen = [&] { if (client_ && client_->isConnected()) client_->updateConnParams(24, 40, 0, 400); };

  uint8_t packet[182]{};
  packet[0] = 1;
  if (!otaDataChar_->writeValue(packet, 1, true)) { aufraeumen(); return fail("BLE-Startbefehl fehlgeschlagen"); }
  if (!expectStatus(1, 0, "BLE-Startstatus fehlt")) { aufraeumen(); return false; }
  const uint8_t* head = reinterpret_cast<const uint8_t*>(&header);
  for (size_t offset = 0; offset < sizeof(header);) {
    if (!connected_ || !otaDataChar_) { aufraeumen(); return fail("BLE-Verbindung abgebrochen"); }
    const size_t count = std::min<size_t>(181, sizeof(header) - offset);
    packet[0] = 2;
    memcpy(packet + 1, head + offset, count);
    if (!otaDataChar_->writeValue(packet, count + 1, true)) { aufraeumen(); return fail("BLE-Paketkopf unterbrochen"); }
    offset += count;
  }
  if (!expectStatus(2, 0, "BLE-Paketkopf nicht bestaetigt")) { aufraeumen(); return false; }

  // Bilddaten: Fenster ohne Einzelquittung, der Sensor meldet seinen Stand (siehe OtaTransfer.h).
  struct GattLink : ota::Link {
    SensorLink& self; File& file; uint32_t filePos = 0; size_t dataBytes;
    GattLink(SensorLink& s, File& f, size_t d) : self(s), file(f), dataBytes(d) {}
    bool connected() override { return self.connected_ && self.otaDataChar_ && self.otaStatusChar_; }
    bool sendAt(uint32_t offset, const uint8_t* data, size_t length) override {
      uint8_t out[5 + 240];
      out[0] = CARAVAN_OTA_OP_DATA_AT;
      memcpy(out + 1, &offset, 4);
      memcpy(out + CARAVAN_OTA_AT_HEADER, data, length);
      const bool ok = self.otaDataChar_->writeValue(out, CARAVAN_OTA_AT_HEADER + length, false);
      if (ok) self.otaSent_ = offset + length;
      return ok;
    }
    bool readStatus(uint32_t& received, uint8_t& phase) override {
      OtaBleStatus reply{};
      if (!self.readOtaStatus(reply)) return false;
      self.otaSensorReceived_ = reply.received;
      self.otaSensorError_ = reply.error;
      received = reply.received; phase = reply.phase;
      return true;
    }
    bool readImage(uint32_t offset, uint8_t* out, size_t length) override {
      if (filePos != offset) { if (!file.seek(sizeof(OtaHeader) + offset)) return false; filePos = offset; }
      if (file.read(out, length) != length) return false;
      filePos += length;
      return true;
    }
    void pauseMs(uint32_t ms) override { delay(ms); }
  } link(*this, package, header.imageSize);
  if (!package.seek(sizeof(header))) { aufraeumen(); return fail("Update-Datei nicht lesbar"); }
  link.filePos = 0;
  if (!otaDataChar_->canWriteNoResponse()) { aufraeumen(); return fail("Sensor-Firmware kennt die schnelle Uebertragung nicht (zuerst per USB aktualisieren)"); }
  // Segmentgroesse an die ausgehandelte MTU anpassen (Kopf 3 Byte ATT + 5 Byte Versatz).
  ota::Config config;
  const int mtu = client_ ? static_cast<int>(client_->getMTU()) : 23;
  const int payload = mtu - 3 - CARAVAN_OTA_AT_HEADER;
  if (payload < 16) { aufraeumen(); return fail("BLE-MTU zu klein fuer das Update"); }
  config.chunk = static_cast<size_t>(std::min(payload, 176));
  ota::Stats stats;
  const uint32_t t0 = millis();
  const ota::Result result = ota::sendImage(link, header.imageSize, config, stats, progress);
  Serial.printf("Sensor-OTA: %lu Byte in %lu ms, %lu Fenster, %lu Byte wiederholt, %lu Statuswiederholungen, %lu volle Warteschlange (MTU %d)\n",
                (unsigned long)stats.acked, (unsigned long)(millis() - t0), (unsigned long)stats.rounds,
                (unsigned long)stats.lostBytes, (unsigned long)stats.statusRetries,
                (unsigned long)stats.sendRetries, mtu);
  if (result != ota::Result::Ok) {
    aufraeumen();
    switch (result) {
      case ota::Result::ConnectionLost: return fail("BLE-Verbindung abgebrochen");
      case ota::Result::SensorFailed:   return fail("Sensor meldet OTA-Fehler");
      case ota::Result::StatusMissing:  return fail("Sensorstand nicht mehr lesbar");
      case ota::Result::Stalled:        return fail("Sensor nimmt keine Daten mehr an");
      case ota::Result::FileError:      return fail("Update-Datei nicht lesbar");
      case ota::Result::SendBlocked:    return fail("BLE-Sendewarteschlange blockiert");
      default:                          return fail("Uebertragung fehlgeschlagen");
    }
  }
  otaSent_ = header.imageSize;
  packet[0] = 4;
  if (!otaDataChar_->writeValue(packet, 1, true)) { aufraeumen(); return fail("BLE-Abschlussbefehl fehlgeschlagen"); }
  const bool done = expectStatus(3, header.imageSize, "Sensor bestaetigt Abschluss nicht");
  if (!done) aufraeumen();
  return done;
}

bool SensorLink::connectTo(const NimBLEAdvertisedDevice* device) {
  if (!client_) {
    client_ = NimBLEDevice::createClient();
    client_->setClientCallbacks(this, false);
    client_->setConnectTimeout(8000);  // NimBLE 2.x: jetzt in Millisekunden
  }
  if (!client_->connect(device)) return false;
  // Verschluesseln, BEVOR wir Charakteristiken anfassen: der Sensor gibt sie
  // nur ueber eine verschluesselte Verbindung heraus. Schlaegt es fehl,
  // trennen wir - eine unverschluesselte Verbindung waere ohnehin nutzlos,
  // weil jeder Zugriff mit "Insufficient Encryption" abgewiesen wuerde.
  if (!client_->secureConnection()) {
    Serial.println("BLE: Verschluesselung fehlgeschlagen - Verbindung verworfen. "
                   "Ist der Sensor schon anderswo gekoppelt? Dann BOOT-Taste am Sensor druecken.");
    client_->disconnect();
    return false;
  }
  NimBLERemoteService* service = client_->getService(kServiceUuid);
  if (!service) { client_->disconnect(); return false; }
  NimBLERemoteCharacteristic* telemetry = service->getCharacteristic(kTelemetryUuid);
  calibrationChar_ = service->getCharacteristic(kCalibrationUuid);
  commandChar_ = service->getCharacteristic(kCommandUuid);
  scanChar_ = service->getCharacteristic(kScanUuid);
  otaDataChar_ = service->getCharacteristic(kOtaDataUuid);
  otaStatusChar_ = service->getCharacteristic(kOtaStatusUuid);
  gasChar_ = service->getCharacteristic(kGasUuid);   // fehlt bei aelterem Sensor: kein Fehler
  bmsReportChar_ = service->getCharacteristic(kBmsReportUuid);   // ebenso
  co2Char_ = service->getCharacteristic(kCo2Uuid);   // ebenso
  if (!telemetry) { client_->disconnect(); return false; }
  telemetry->subscribe(true, telemetryNotifyCb);
  if (gasChar_ && gasChar_->canNotify()) gasChar_->subscribe(true, gasNotifyCb);
  if (co2Char_ && co2Char_->canNotify()) co2Char_->subscribe(true, co2NotifyCb);
  if (bmsReportChar_) {
    if (bmsReportChar_->canRead()) { const std::string v = bmsReportChar_->readValue(); onBmsReportNotify(reinterpret_cast<const uint8_t*>(v.data()), v.size()); }
    if (bmsReportChar_->canNotify()) bmsReportChar_->subscribe(true, bmsReportNotifyCb);
  }
  connected_ = true;
  Serial.printf("Sensor connected via BLE: %s\n", device->getAddress().toString().c_str());
  return true;
}

void SensorLink::performScan(uint32_t seconds) {
  scanBusy_ = true;
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setActiveScan(true);
  scan->setInterval(80);
  scan->setWindow(50);
  NimBLEScanResults results = scan->getResults(seconds * 1000, false);  // NimBLE 2.x: ms, blockierend

  // Ergebnisse ausserhalb des Spinlocks aufbauen (String/Heap-Allokation!),
  // erst danach als POD unter Spinlock uebernehmen.
  FoundRaw temp[kMaxFound];
  size_t count = 0;
  for (int i = 0; i < results.getCount() && count < kMaxFound; ++i) {
    const NimBLEAdvertisedDevice* device = results.getDevice(i);  // NimBLE 2.x: Pointer
    if (!device->isAdvertisingService(kServiceUuid)) continue;
    const std::string mac = device->getAddress().toString();
    const std::string name = device->haveName() ? device->getName() : std::string(CARAVAN_BLE_NAME);
    strncpy(temp[count].mac, mac.c_str(), sizeof(temp[count].mac) - 1);
    temp[count].mac[sizeof(temp[count].mac) - 1] = '\0';
    strncpy(temp[count].name, name.c_str(), sizeof(temp[count].name) - 1);
    temp[count].name[sizeof(temp[count].name) - 1] = '\0';
    temp[count].rssi = device->getRSSI();
    ++count;
  }
  scan->clearResults();

  portENTER_CRITICAL(&scanMux_);
  for (size_t i = 0; i < count; ++i) foundRaw_[i] = temp[i];
  foundCount_ = count;
  portEXIT_CRITICAL(&scanMux_);
  scanBusy_ = false;
}

size_t SensorLink::copyScanResults(Found* out, size_t max) {
  FoundRaw temp[kMaxFound];
  size_t count;
  portENTER_CRITICAL(&scanMux_);
  count = foundCount_ < kMaxFound ? foundCount_ : kMaxFound;
  for (size_t i = 0; i < count; ++i) temp[i] = foundRaw_[i];
  portEXIT_CRITICAL(&scanMux_);
  const size_t n = count < max ? count : max;
  for (size_t i = 0; i < n; ++i) {
    out[i].mac = temp[i].mac;
    out[i].name = temp[i].name;
    out[i].rssi = temp[i].rssi;
  }
  return n;
}

void SensorLink::requestScan(uint32_t seconds) {
  pendingScanSeconds_ = seconds;
  scanRequested_ = true;
}

void SensorLink::requestSelect(const String& mac) {
  portENTER_CRITICAL(&selMux_);
  strncpy(pendingSelectMac_, mac.c_str(), sizeof(pendingSelectMac_) - 1);
  pendingSelectMac_[sizeof(pendingSelectMac_) - 1] = '\0';
  portEXIT_CRITICAL(&selMux_);
  selectRequested_ = true;
}

void SensorLink::tick() {
  // 1) Kopplungs-Anfragen aus dem Web-/UI-Thread abarbeiten (nur hier wird BLE
  //    angefasst -> keine Race auf dem NimBLEScan-Singleton).
  if (selectRequested_) {
    selectRequested_ = false;
    portENTER_CRITICAL(&selMux_);
    strncpy(targetMac_, pendingSelectMac_, sizeof(targetMac_) - 1);
    targetMac_[sizeof(targetMac_) - 1] = '\0';
    portEXIT_CRITICAL(&selMux_);
    targetLen_ = strlen(targetMac_);
    if (client_ && connected_) client_->disconnect();
    connected_ = false;
    invalidateTelemetry();  // Sensorwechsel: alten Stand nicht weitertragen
    lastAttemptAt_ = 0;  // sofort neu verbinden
  }
  if (scanRequested_) {
    scanRequested_ = false;
    performScan(pendingScanSeconds_);
    return;
  }

  // 2) Bei bestehender Verbindung: BMS/Victron-Geraetesuche-Requests + Report-Poll.
  if (connected_) { scanBackoffIdx_ = 0; processDeviceScan(); return; }
  // Ohne gespeicherte Adresse gibt es nichts zu verbinden - dann gar nicht erst
  // suchen. Spart Funkzeit und haelt der manuellen Suche im Assistenten den
  // Weg frei, die ueber requestScan() laeuft.
  if (!targetLen_) return;
  // Backoff statt Dauersuche: vorher lief alle 4 s ein 4-s-Scan, also praktisch
  // 100 % Duty-Cycle, solange der Sensor fehlte - dauerhafte Funklast neben dem
  // laufenden WLAN-AP. Jetzt 4 s Scan, dann wachsende Pause.
  static const uint32_t kBackoff[] = {4000, 8000, 15000, 30000, 30000};
  if (millis() - lastAttemptAt_ < kBackoff[scanBackoffIdx_]) return;
  lastAttemptAt_ = millis();
  if (scanBackoffIdx_ < 4) ++scanBackoffIdx_;

  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setActiveScan(true);
  scan->setInterval(60);
  scan->setWindow(45);
  NimBLEScanResults results = scan->getResults(4000, false);  // eigener Task, blockiert nur diesen
  for (int i = 0; i < results.getCount(); ++i) {
    const NimBLEAdvertisedDevice* device = results.getDevice(i);  // NimBLE 2.x: Pointer
    if (!device->isAdvertisingService(kServiceUuid)) continue;
    // Nur die ausgewaehlte Adresse. Frueher galt bei leerem targetMac_ "nimm
    // das erste Geraet, das sich als Caravan-Sensor meldet" - nach einem
    // Zuruecksetzen koppelte sich das Display dadurch stillschweigend selbst
    // neu, und ein fremdes Geraet mit demselben Dienst waere ebenso
    // uebernommen worden. Ausgewaehlt wird im Assistenten unter "BLE-Geraete".
    if (!String(device->getAddress().toString().c_str()).equalsIgnoreCase(targetMac_)) continue;
    if (connectTo(device)) scanBackoffIdx_ = 0;
    break;
  }
  scan->clearResults();
}

// --- Manuelle BMS/Victron-Geraetesuche (nur im Sensor-Task ausgefuehrt) -------
void SensorLink::processDeviceScan() {
  if (devScanReq_) {
    devScanReq_ = false;
    if (commandChar_) { uint8_t c[2] = {BLE_CMD_SCAN_START, devScanReqRole_}; commandChar_->writeValue(c, sizeof(c), true); }
    devScanWatchUntil_ = millis() + 12000;
  }
  if (devSelectReq_) {
    devSelectReq_ = false;
    uint8_t c[8] = {BLE_CMD_SELECT_DEVICE, 0};
    portENTER_CRITICAL(&devReqMux_);
    c[1] = devSelectRole_;
    memcpy(c + 2, devSelectMac_, 6);
    portEXIT_CRITICAL(&devReqMux_);
    if (commandChar_) commandChar_->writeValue(c, sizeof(c), true);
    devScanWatchUntil_ = millis() + 4000;
  }
  if (devClearReq_) {
    devClearReq_ = false;
    if (commandChar_) { uint8_t c[2] = {BLE_CMD_CLEAR_DEVICE, devClearRole_}; commandChar_->writeValue(c, sizeof(c), true); }
    devScanWatchUntil_ = millis() + 4000;
  }
  if (romAssignReq_ && commandChar_) {
    romAssignReq_ = false;
    uint8_t befehl[10] = {BLE_CMD_SET_DS18B20};
    portENTER_CRITICAL(&devReqMux_);
    befehl[1] = romAssignRole_;
    memcpy(befehl + 2, romAssignRom_, 8);
    portEXIT_CRITICAL(&devReqMux_);
    commandChar_->writeValue(befehl, sizeof(befehl), true);
    devScanWatchUntil_ = millis() + 4000;   // Liste gleich wieder holen
  }
  if (gasCalReq_ && commandChar_) {
    gasCalReq_ = false;
    uint8_t befehl[5] = {BLE_CMD_GAS_CALIBRATE};
    const float kg = gasCalKg_;
    memcpy(befehl + 1, &kg, sizeof(float));
    commandChar_->writeValue(befehl, sizeof(befehl), true);
  }
  if (bmsReportChar_ && bmsReportReadPending_) {   // ganzen BMS-Bericht per Lesezugriff holen
    bmsReportReadPending_ = false;
    NimBLEAttValue voll = bmsReportChar_->readValue();
    if (voll.length() > 0) {
      const size_t n = voll.length() < sizeof(bmsReport_) - 1 ? voll.length() : sizeof(bmsReport_) - 1;
      portENTER_CRITICAL(&mux_);
      memcpy(bmsReport_, voll.data(), n); bmsReport_[n] = '\0'; bmsReportLen_ = n;
      portEXIT_CRITICAL(&mux_);
    }
  }
  // Scan-Report vom Sensor pollen, solange ein Dialog "beobachtet".
  if (scanChar_ && static_cast<int32_t>(millis() - devScanWatchUntil_) < 0 && millis() - lastDevScanReadAt_ > 700) {
    lastDevScanReadAt_ = millis();
    NimBLEAttValue value = scanChar_->readValue();
    // Zwei Berichte teilen sich diese Charakteristik. Sie sind unterschiedlich
    // lang, zusaetzlich unterscheidet das kind-Feld - beides wird geprueft,
    // damit ein unerwartetes Paket nicht als das falsche gelesen wird.
    if (value.length() == sizeof(BleRomReport) &&
        reinterpret_cast<const BleRomReport*>(value.data())->kind == SCAN_KIND_DS18B20) {
      BleRomReport eingang;
      memcpy(&eingang, value.data(), sizeof(eingang));
      const uint8_t kMax = sizeof(eingang.entries) / sizeof(eingang.entries[0]);
      if (eingang.count > kMax) eingang.count = kMax;   // count kommt vom Draht
      portENTER_CRITICAL(&devScanMux_);
      romReport_ = eingang;
      romValid_ = true;
      portEXIT_CRITICAL(&devScanMux_);
    } else if (value.length() == sizeof(BleScanReport)) {
      // Die Gesamtlaenge sagt nichts ueber den Inhalt: count kommt als uint8_t vom
      // Draht und darf entries[] nicht ueberschreiten (sonst liest jeder Leser
      // hinter das Array). Deshalb hier, an der einzigen Aufnahmestelle, klemmen.
      BleScanReport incoming;
      memcpy(&incoming, value.data(), sizeof(incoming));
      const uint8_t kMaxEntries = sizeof(incoming.entries) / sizeof(incoming.entries[0]);
      if (incoming.count > kMaxEntries) incoming.count = kMaxEntries;
      // Namen sind Fremdtext aus BLE-Advertisements -> Nullterminierung erzwingen.
      for (uint8_t i = 0; i < kMaxEntries; ++i)
        incoming.entries[i].name[sizeof(incoming.entries[i].name) - 1] = '\0';
      portENTER_CRITICAL(&devScanMux_);
      devScanReport_ = incoming;
      devScanValid_ = true;
      portEXIT_CRITICAL(&devScanMux_);
    }
  }
}

void SensorLink::requestDeviceScan(uint8_t role) {
  devScanReqRole_ = role;
  devScanReq_ = true;
  devScanWatchUntil_ = millis() + 12000;  // Dialog beobachtet ab jetzt
}

void SensorLink::requestDeviceSelect(uint8_t role, const uint8_t mac[6]) {
  portENTER_CRITICAL(&devReqMux_);
  devSelectRole_ = role;
  memcpy(devSelectMac_, mac, 6);
  portEXIT_CRITICAL(&devReqMux_);
  devSelectReq_ = true;
}

void SensorLink::requestDeviceClear(uint8_t role) {
  devClearRole_ = role;
  devClearReq_ = true;
}

void SensorLink::requestRomList() {
  // Gleiche Mechanik wie die BLE-Suche; der Sensor antwortet sofort, weil die
  // Adressen am OneWire-Bus ohne Funksuchlauf bekannt sind.
  requestDeviceScan(BLE_DEV_DS18B20);
}

bool SensorLink::copyRomList(BleRomReport& out) {
  portENTER_CRITICAL(&devScanMux_);
  const bool da = romValid_;
  if (da) out = romReport_;
  portEXIT_CRITICAL(&devScanMux_);
  return da;
}

void SensorLink::requestDs18b20Assign(uint8_t rolle, const uint8_t rom[8]) {
  portENTER_CRITICAL(&devReqMux_);
  romAssignRole_ = rolle;
  memcpy(romAssignRom_, rom, 8);
  portEXIT_CRITICAL(&devReqMux_);
  romAssignReq_ = true;
}

void SensorLink::requestGasCalibrate(float referenzKg) {
  gasCalKg_ = referenzKg;
  gasCalReq_ = true;
}

bool SensorLink::copyDeviceScan(BleScanReport& out) {
  portENTER_CRITICAL(&devScanMux_);
  const bool have = devScanValid_;
  if (have) out = devScanReport_;
  portEXIT_CRITICAL(&devScanMux_);
  return have;
}
