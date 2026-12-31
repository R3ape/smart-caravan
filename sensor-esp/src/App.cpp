#include "App.h"

#include <math.h>
#include <string.h>
#include <string>
#include <Update.h>
#include <esp_ota_ops.h>
#include "Config.h"
#include "Version.h"
#include "PairingPolicy.h"
#include "SolarState.h"

namespace {
VictronBle* activeVictronBle = nullptr;
App* activeApp = nullptr;
const NimBLEUUID JBD_SVC("0000ff00-0000-1000-8000-00805f9b34fb");

// "aa:bb:cc:dd:ee:ff" -> 6 Bytes (MSB-first). Leerer/ungueltiger String -> alles 0.
int hexNibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// Strikter MAC-Parser: genau sechs Hex-Bytefelder, durch ":" getrennt, nichts
// dahinter. Vorher wurde sscanf("%x") mit int* benutzt - formal undefiniert
// (verlangt unsigned int*) und ausserdem zu nachsichtig: "1ff:2:3:4:5:6" wurde
// stillschweigend auf 0xFF gekuerzt, "aa:bb:cc:dd:ee:ff-muell" akzeptiert.
bool parseMac(const char* s, uint8_t out[6]) {
  memset(out, 0, 6);
  if (!s) return false;
  const char* p = s;
  for (int i = 0; i < 6; ++i) {
    if (i) { if (*p != ':') return false; ++p; }
    int hi = hexNibble(*p);
    if (hi < 0) return false;
    ++p;
    int lo = hexNibble(*p);
    if (lo < 0) return false;   // genau zwei Stellen je Feld -> keine Kuerzung moeglich
    ++p;
    out[i] = static_cast<uint8_t>((hi << 4) | lo);
  }
  return *p == '\0';       // kein Resttext
}
void macToString(const uint8_t mac[6], char out[18]) {
  snprintf(out, 18, "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

JbdBms* activeBms = nullptr;

// Ein einziger Scan speist alle Interessenten. Laeuft im BLE-Host-Task.
void observeBleAdvertisement(NimBLEAdvertisedDevice* device) {
  if (activeVictronBle) activeVictronBle->onAdvertisement(device);
  if (activeBms) activeBms->onAdvertisement(device);
  if (activeApp) {
    activeApp->collectScanCandidate(device);
    activeApp->feedMopeka(device);
    activeApp->feedSenso4s(device);
  }
}

// Wird am Ende jedes Scanfensters vom NimBLE-Host gerufen.
void onScanFinished(NimBLEScanResults) { if (activeApp) activeApp->noteScanFinished(); }

// Eigene Callback-Klasse: ersetzt die frueher in JbdBms haengende.
class SharedScanCallbacks : public NimBLEAdvertisedDeviceCallbacks {
  void onResult(NimBLEAdvertisedDevice* device) override { observeBleAdvertisement(device); }
} sharedScanCallbacks;

// Zaehlt aufeinanderfolgende Kopplungsfehler. Siehe CARAVAN_BLE_MAX_PAIR_FAILS
// in BleLink.h: haeufen sie sich, sind die gespeicherten Bindungen vermutlich
// halbseitig kaputt - dann alles wegwerfen und neu koppeln lassen.
uint8_t g_pairFails = 0;
// Kopplungsfenster (BOOT-Taste), siehe PairingPolicy.h. 0 = zu.
uint32_t g_pairWindowUntil = 0;
pairing::Button g_bootButton;

// Startet das Advertising neu, sobald das Display die Verbindung trennt,
// damit es sich wieder koppeln kann.
class ServerCallbacks : public NimBLEServerCallbacks {
  // Nur ein gekoppeltes Display darf verbinden, solange kein Kopplungsfenster
  // offen ist und schon etwas gekoppelt wurde. Der Rest wird sofort getrennt;
  // lesen koennte er ohnehin nichts (die Charakteristiken verlangen Verschluesselung).
  void onConnect(NimBLEServer* server, ble_gap_conn_desc* desc) override {
    const int bonds = NimBLEDevice::getNumBonds();
    const bool bonded = desc && NimBLEDevice::isBonded(NimBLEAddress(desc->peer_id_addr));
    const bool fenster = pairing::windowOpen(millis(), g_pairWindowUntil);
    if (!pairing::allowConnection(bonds, bonded, fenster)) {
      Serial.println("BLE: unbekanntes Geraet abgewiesen - zum neu Koppeln BOOT-Taste druecken");
      if (desc) server->disconnect(desc->conn_handle);
      return;
    }
    Serial.println("Display connected via BLE");
  }
  void onDisconnect(NimBLEServer* server) override {
    if (activeApp) activeApp->abortOta();
    Serial.println("Display disconnected; restarting advertising");
    NimBLEDevice::startAdvertising();
  }
  void onAuthenticationComplete(ble_gap_conn_desc* desc) override {
    if (desc && desc->sec_state.encrypted) {
      g_pairFails = 0;
      Serial.printf("BLE gekoppelt: verschluesselt=%d bonded=%d\n",
                    desc->sec_state.encrypted, desc->sec_state.bonded);
      // Wurde ueber das Kopplungsfenster ein neues Display gekoppelt, bleibt nur
      // dieses: alte Bindungen fliegen raus und das Fenster schliesst sich.
      if (desc->sec_state.bonded && pairing::windowOpen(millis(), g_pairWindowUntil)) {
        const NimBLEAddress peer(desc->peer_id_addr);
        for (int i = NimBLEDevice::getNumBonds() - 1; i >= 0; --i) {
          const NimBLEAddress a = NimBLEDevice::getBondedAddress(i);
          if (a != peer) NimBLEDevice::deleteBond(a);
        }
        g_pairWindowUntil = 0;
        Serial.println("BLE: Kopplungsfenster geschlossen, nur das neue Display bleibt gekoppelt");
      }
      return;
    }
    // Nicht verschluesselt zustande gekommen -> Verbindung ist wertlos.
    ++g_pairFails;
    Serial.printf("BLE-Kopplung fehlgeschlagen (%u von %u)\n",
                  g_pairFails, (unsigned)CARAVAN_BLE_MAX_PAIR_FAILS);
    if (g_pairFails >= CARAVAN_BLE_MAX_PAIR_FAILS) {
      g_pairFails = 0;
      Serial.println("Gespeicherte BLE-Bindungen werden verworfen (Selbstheilung)");
      NimBLEDevice::deleteAllBonds();
    }
    if (desc) NimBLEDevice::getServer()->disconnect(desc->conn_handle);
  }
};

class CalibrationCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* characteristic) override {
    if (activeApp) activeApp->applyCalibration(characteristic->getValue().data(), characteristic->getValue().length());
  }
};

class CommandCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* characteristic) override {
    if (activeApp) activeApp->handleCommand(characteristic->getValue().data(), characteristic->getValue().length());
  }
};

class OtaCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* characteristic) override {
    const std::string value = characteristic->getValue();
    if (activeApp) activeApp->handleOtaPacket(
        reinterpret_cast<const uint8_t*>(value.data()), value.length());
  }
};

ServerCallbacks serverCallbacks;
CalibrationCallbacks calibrationCallbacks;
CommandCallbacks commandCallbacks;
OtaCallbacks otaCallbacks;
}  // namespace

void App::begin() {
  Serial.begin(config::SERIAL_BAUD);
  Serial.println("Caravan Cockpit Sensor ESP starting (BLE link, no Wi-Fi)");
  activeApp = this;
  preferences_.begin("caravan", false);
  demoEnabled_ = preferences_.getBool("demo", false);
  // DS18B20-Zuordnung: gespeicherte ROM-Adressen bevorzugen, sonst die
  // Vorgaben aus Config.h (die dort leer sein duerfen).
  {
    uint8_t aussen[8]{}, vorzelt[8]{};
    if (preferences_.getBytesLength("dsOut") != 8)
      TemperatureSensors::parseRom(config::climate::OUTSIDE_ROM, aussen);
    else preferences_.getBytes("dsOut", aussen, 8);
    if (preferences_.getBytesLength("dsAwn") != 8)
      TemperatureSensors::parseRom(config::climate::AWNING_ROM, vorzelt);
    else preferences_.getBytes("dsAwn", vorzelt, 8);
    temperatures_.setAssignment(aussen, vorzelt);
  }
  gasOffset_ = preferences_.getLong("gasOff", config::gas::CAL_OFFSET);
  gasScale_ = preferences_.getFloat("gasScale", config::gas::CAL_SCALE);
  gasBottleTareKg_ = preferences_.getFloat("gasTare", config::gas::BOTTLE_TARE_KG);
  gasCapacityKg_ = preferences_.getFloat("gasCap", config::gas::GAS_FULL_KG);
  gasSource_ = preferences_.getUChar("gasSrc", GAS_SRC_HX711);
  gasReaderDisplay_ = preferences_.getUChar("gasRdr", 0) == 1;
  if (gasSource_ != GAS_SRC_MOPEKA && gasSource_ != GAS_SRC_SENSO4S) gasSource_ = GAS_SRC_HX711;
  mopekaEmptyMm_ = preferences_.getFloat("mopEmp", 0.0F);
  mopekaFullMm_ = preferences_.getFloat("mopFull", 0.0F);
  {
    uint8_t mac[6];
    if (parseMac(preferences_.getString("mopMac", "").c_str(), mac)) setMopekaTarget(mac);
    if (parseMac(preferences_.getString("senMac", "").c_str(), mac)) setSenso4sTarget(mac);
  }
  modulesMask_ = (uint16_t)preferences_.getUShort("modMask", 0xFFFF);  // alle an by default
  victronPrio_ = (uint8_t)preferences_.getUChar("vicPrio", VICTRON_PRIO_AUTO);
  const String storedVictronKey = preferences_.getString("vicKey", "");
  const String storedVictronAddress = preferences_.getString("vicAddr", "");
  if (storedVictronKey.length()) victronBle_.setKey(storedVictronKey);
  if (storedVictronAddress.length()) victronBle_.setAddress(storedVictronAddress);

  // JbdBms::begin() initialisiert NimBLE (Client/Scanner). Danach richten wir
  // zusaetzlich den BLE-Server fuer das Display ein (Doppelrolle).
  Serial.println("Starting JBD BLE client...");
  activeVictronBle = &victronBle_;
  activeBms = &bms_;
  bms_.begin();   // initialisiert NimBLE
  {
    // Scan-Parameter zentral: kurzes Fenster im Intervall haelt die Funklast
    // niedrig und laesst dem BLE-Server (Display-Link) Luft.
    NimBLEScan* scan = NimBLEDevice::getScan();
    scan->setAdvertisedDeviceCallbacks(&sharedScanCallbacks);
    scan->setInterval(160);   // 100 ms
    scan->setWindow(96);      //  60 ms  -> ~60 % innerhalb des Fensters (vorher 30 %: ein Victron-Paket wurde nur
                              //  mit etwa 30 % Wahrscheinlichkeit gehoert, ein ganzes 3-s-Fenster blieb oft leer)
    scan->setActiveScan(false);  // passiv reicht: Victron sendet im Advertisement
  }
  // Gespeicherte BMS-MAC (manuelle Kopplung) -> nur zu diesem Geraet verbinden.
  bms_.setPassword(preferences_.getString("bmsPw", "").c_str());   // leer = Werkspasswort
  const String storedBmsAddr = preferences_.getString("bmsAddr", config::bms::ADDRESS);
  bms_.setTargetAddress(storedBmsAddr);
  bms_.setSuspended(!(modulesMask_ & MOD_BMS));  // deaktiviertes BMS gar nicht erst verbinden
  victronBle_.begin();
  Serial.println("Starting BLE server for display link...");
  beginBle();
  updateScanChar(false);  // Scan-Charakteristik mit aktueller Auswahl initialisieren
  Serial.println("Starting I2C sensors...");
  i2c_.begin();
  co2Mode_ = preferences_.getUChar("co2Mode", 0);
  co2Asc_ = preferences_.getUChar("co2Asc", 1);
  co2_.begin(co2Mode_ == 1, co2Asc_ != 0);
  Serial.println("Starting temperature sensors...");
  temperatures_.begin();
  Serial.println("Starting water sensor...");
  water_.begin();
  Serial.println("Starting VE.Direct...");
  veDirect_.begin();
  refreshCalibrationChar();
  // Der Arduino-Bootloader ist mit OTA-Rollback gebaut. Ein neues Image nach
  // erfolgreicher Initialisierung bestaetigen, sonst faellt es beim naechsten
  // Neustart trotz funktionierendem Sensor auf die alte Version zurueck.
  esp_ota_img_states_t otaState;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &otaState) == ESP_OK &&
      otaState == ESP_OTA_IMG_PENDING_VERIFY) {
    if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK)
      Serial.println("Sensor-OTA nach Start bestaetigt");
  }
  Serial.println("Sensor ESP ready (BLE)");
}

void App::beginBle() {
  NimBLEDevice::setMTU(185);  // 182 Byte Nutzlast: Telemetrie und OTA-Bloecke
  // Sicherheit MUSS vor createServer() stehen. Achtung: das gilt global, also
  // auch fuer die Central-Rolle dieses Geraets (JbdBms verbindet sich zum BMS).
  // Das BMS verlangt keine Kopplung, daher aendert sich dort nichts - nach dem
  // Aufspielen aber ausdruecklich nachpruefen.
  // Just Works: Bonding und Secure Connections, kein Passkey (siehe BleLink.h).
  NimBLEDevice::setSecurityAuth(true /*bonding*/, false /*mitm*/, true /*sc*/);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  pinMode(0, INPUT_PULLUP);  // BOOT-Taste des Boards: Kopplungsfenster oeffnen

  NimBLEServer* server = NimBLEDevice::createServer();
  server->setCallbacks(&serverCallbacks);
  NimBLEService* service = server->createService(CARAVAN_SVC_UUID);
  // _ENC: Lesen und Schreiben nur ueber eine verschluesselte Verbindung. Ohne
  // diese Flags waere das Pairing zwar moeglich, aber niemand muesste es
  // benutzen - ein Fremder koennte weiterhin unverschluesselt lesen und
  // Kommandos schreiben.
  telemetryChar_ = service->createCharacteristic(
      CARAVAN_CHR_TELEMETRY,
      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC |
      NIMBLE_PROPERTY::NOTIFY);
  calibrationChar_ = service->createCharacteristic(
      CARAVAN_CHR_CALIBRATION,
      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC |
      NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC);
  calibrationChar_->setCallbacks(&calibrationCallbacks);
  commandChar_ = service->createCharacteristic(
      CARAVAN_CHR_COMMAND,
      NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC);
  commandChar_->setCallbacks(&commandCallbacks);
  scanChar_ = service->createCharacteristic(
      CARAVAN_CHR_SCAN,
      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC |
      NIMBLE_PROPERTY::NOTIFY);
  NimBLECharacteristic* otaData = service->createCharacteristic(
      CARAVAN_CHR_OTA_DATA,
      NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR |
      NIMBLE_PROPERTY::WRITE_ENC);
  otaData->setCallbacks(&otaCallbacks);
  otaStatusChar_ = service->createCharacteristic(
      CARAVAN_CHR_OTA_STATUS,
      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC);
  otaPublishStatus();
  gasChar_ = service->createCharacteristic(
      CARAVAN_CHR_GAS,
      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC |
      NIMBLE_PROPERTY::NOTIFY);
  bmsReportChar_ = service->createCharacteristic(
      CARAVAN_CHR_BMSREPORT,
      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC |
      NIMBLE_PROPERTY::NOTIFY);
  co2Char_ = service->createCharacteristic(
      CARAVAN_CHR_CO2,
      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC |
      NIMBLE_PROPERTY::NOTIFY);
  publishCo2();
  service->start();

  NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
  advertising->addServiceUUID(CARAVAN_SVC_UUID);
  advertising->setName(CARAVAN_BLE_NAME);
  advertising->setScanResponse(true);
  advertising->start();
  Serial.printf("BLE advertising as '%s'\n", CARAVAN_BLE_NAME);
}

void App::tick() {
  if (g_bootButton.update(digitalRead(0) == LOW, millis())) {
    g_pairWindowUntil = pairing::openWindow(millis());
    Serial.printf("BLE: Kopplung fuer %u Minuten freigegeben (BOOT-Taste)\n",
                  (unsigned)(pairing::kWindowMs / 60000UL));
  }
  if (otaRebootAt_ && static_cast<int32_t>(millis() - otaRebootAt_) >= 0) ESP.restart();
  // Deaktivierte Module werden nicht mehr abgefragt (spart Zeit/Funk; kein
  // Reconnect). BME280 und BNO055 teilen sich i2c_ -> tick, wenn eines aktiv ist;
  // die zwei DS18B20 teilen sich temperatures_ -> tick, wenn Aussen oder Vorzelt aktiv.
  if (modulesMask_ & (MOD_INSIDE | MOD_LEVEL)) i2c_.tick();
  tickCo2();
  int8_t levelCommand;
  portENTER_CRITICAL(&levelCommandMux_);
  levelCommand = pendingLevelCommand_;
  pendingLevelCommand_ = -1;
  portEXIT_CRITICAL(&levelCommandMux_);
  if (levelCommand == 0) {
    Serial.println(i2c_.lernWaagerecht() ? "Einbaulage: Referenz aufgenommen"
                                         : "Einbaulage: Referenz abgelehnt");
  } else if (levelCommand == 1) {
    Serial.printf("Einbaulage: Bewegung %.2f Grad\n", i2c_.lernVorn());
  } else if (levelCommand >= 2 && levelCommand <= 7) {
    Serial.println(i2c_.lernManuell(levelCommand - 2)
                       ? "Einbaulage: manuelle Achse uebernommen"
                       : "Einbaulage: manuelle Achse abgelehnt");
  } else if (levelCommand == 8) {
    i2c_.lernRichtungenUmkehren();
  }
  if (modulesMask_ & (MOD_OUTSIDE | MOD_AWNING)) temperatures_.tick();
  if (modulesMask_ & MOD_WATER) water_.tick();
  if (modulesMask_ & MOD_VICTRON) { veDirect_.tick(); victronBle_.tick(); }
  // Waehrend das Display ein Update uebertraegt, gehoert der Funk dem Transfer: kein
  // Scan (Victron/Mopeka/Suche), keine BMS-Abfragen. Die Scanfenster und die
  // BMS-Verbindung teilen sich den Funk mit der Display-Verbindung; jede Stoerung dort
  // kostete bisher Durchsatz oder brach die Uebertragung bei 80-95 % ab.
  if (otaBusy() != otaQuiet_) {
    otaQuiet_ = otaBusy();
    bms_.setSuspended(otaQuiet_ ? true : !(modulesMask_ & MOD_BMS));
    if (otaQuiet_) {
      scanActive_ = false;
      if (scanRunning_) { NimBLEScan* scan = NimBLEDevice::getScan(); if (scan->isScanning()) scan->stop(); noteScanFinished(); }
      Serial.println("Sensor-OTA: Funk wird fuer die Uebertragung freigehalten");
    } else {
      Serial.printf("Sensor-OTA: Funk wieder frei (%lu Pakete verworfen)\n", (unsigned long)otaDropped_);
    }
  }
  bms_.tick();  // respektiert setSuspended() (bei deaktiviertem BMS pausiert)
  {
    char bericht[480]; size_t laenge = 0;
    if (bmsReportChar_ && bms_.takeReport(bericht, sizeof(bericht), laenge)) {
      bmsReportChar_->setValue(reinterpret_cast<uint8_t*>(bericht), laenge);
      bmsReportChar_->notify();
    }
  }
  senso4s_.setSuspended(otaQuiet_ || gasReaderDisplay_ || gasEffective() != GAS_SRC_SENSO4S);
  senso4s_.tick();   // kurze Verbindung in eigener Aufgabe, nur wenn faellig
  if (!otaQuiet_) serviceScan();  // gemeinsamer, nicht blockierender Scan
  if (scanReportDirty_) { scanReportDirty_ = false; updateScanChar(true); }
  if (scanStartReq_) {  // aus BLE-Callback angefordert, hier im Haupt-Task ausfuehren
    scanStartReq_ = false;
    // Waehrend des Updates wird keine Geraetesuche gestartet (Funk gehoert dem Transfer).
    // Die OneWire-Fuehler brauchen keinen Funksuchlauf - ihre Adressen liegen
    // sofort vor. Deshalb hier direkt melden statt einen Scan zu starten.
    if (!otaQuiet_) {
      if (scanStartRole_ == BLE_DEV_DS18B20) updateRomChar();
      else startDeviceScan(scanStartRole_);
    }
  }
  if (scanActive_ && millis() >= scanEndAt_) {
    scanActive_ = false;
    bms_.setSuspended(!(modulesMask_ & MOD_BMS));  // bei deaktiviertem BMS pausiert lassen
    updateScanChar(true);
    Serial.printf("Manual BLE scan done: %u candidates\n", scanReport_.count);
  }
  if (millis() - lastNotifyAt_ >= 1000) {
    lastNotifyAt_ = millis();
    publishTelemetry();
  }
}

void App::otaPublishStatus() {
  if (otaStatusChar_)
    otaStatusChar_->setValue(reinterpret_cast<uint8_t*>(&otaStatus_), sizeof(otaStatus_));
}

void App::otaFail(uint8_t error) {
  Update.abort();
  otaStatus_.phase = 4;
  otaStatus_.error = error;
  otaPublishStatus();
  Serial.printf("Sensor-OTA abgebrochen: Fehler %u, %lu/%lu Byte\n", error,
                (unsigned long)otaStatus_.received, (unsigned long)otaStatus_.expected);
}

void App::abortOta() {
  if (otaStatus_.phase == 1 || otaStatus_.phase == 2) otaFail(9);
}

void App::handleOtaPacket(const uint8_t* data, size_t length) {
  if (!data || length < 1) return;
  const uint8_t op = data[0];
  if (op == 1 && length == 1) {
    if (otaStatus_.phase == 2) Update.abort();
    otaStatus_ = OtaBleStatus{};
    otaStatus_.phase = 1;
    otaHeaderBytes_ = 0;
    otaPublishStatus();
    return;
  }
  if (op == 2 && otaStatus_.phase == 1 && length > 1) {
    const size_t bytes = length - 1;
    if (otaHeaderBytes_ + bytes > sizeof(otaHeader_)) { otaFail(1); return; }
    memcpy(reinterpret_cast<uint8_t*>(&otaHeader_) + otaHeaderBytes_, data + 1, bytes);
    otaHeaderBytes_ += bytes;
    if (otaHeaderBytes_ == sizeof(otaHeader_)) {
      if (!otaHeaderValid(otaHeader_, "SENS", 0x1E0000)) { otaFail(2); return; }
      otaStatus_.expected = otaHeader_.imageSize;
      if (!otaDigest_.begin() || !Update.begin(otaHeader_.imageSize, U_FLASH)) {
        otaFail(3); return;
      }
      otaStatus_.phase = 2;
    }
    otaPublishStatus();
    return;
  }
  if (op == 3 && otaStatus_.phase == 2 && length > 1) {
    otaAcceptData(data + 1, length - 1);
    return;
  }
  // Operation 5: Datenpaket mit Versatz (Fenster ohne Einzelquittung). Ein Paket,
  // das nicht genau an den bisherigen Stand anschliesst, ist KEIN Fehler: das
  // Display liest den Stand und setzt dort neu an. Nachzuegler nach einem Fehler
  // werden still verworfen, damit sie den urspruenglichen Fehlercode nicht ueberschreiben.
  if (op == CARAVAN_OTA_OP_DATA_AT) {
    if (otaStatus_.phase != 2 || length <= CARAVAN_OTA_AT_HEADER) return;
    uint32_t offset;
    memcpy(&offset, data + 1, sizeof(offset));
    if (otaOffsetVerdict(offset, otaStatus_.received) != OTA_AT_ACCEPT) { ++otaDropped_; return; }
    otaAcceptData(data + CARAVAN_OTA_AT_HEADER, length - CARAVAN_OTA_AT_HEADER);
    return;
  }
  if (op == 4 && length == 1 && otaStatus_.phase == 2) {
    if (otaStatus_.received != otaStatus_.expected ||
        !otaDigest_.matches(otaHeader_.imageSha256)) { otaFail(5); return; }
    if (!Update.end()) { otaFail(6); return; }
    otaStatus_.phase = 3;
    otaPublishStatus();
    otaRebootAt_ = millis() + 3000;
    Serial.println("Sensor-OTA erfolgreich; Neustart folgt");
    return;
  }
  otaFail(7);
}

// Nimmt die naechsten Image-Bytes an: Kopf des ersten Pakets pruefen, in den Hash
// einrechnen und in den Flash schreiben.
bool App::otaAcceptData(const uint8_t* payload, size_t bytes) {
  if (otaStatus_.received == 0 &&
      (bytes < 14 || payload[0] != 0xE9 || payload[12] != 0 || payload[13] != 0)) {
    otaFail(8); return false;
  }
  if (bytes > otaStatus_.expected - otaStatus_.received ||
      !otaDigest_.add(payload, bytes) ||
      Update.write(const_cast<uint8_t*>(payload), bytes) != bytes) {
    otaFail(4); return false;
  }
  otaStatus_.received += bytes;
  otaPublishStatus();
  return true;
}

long App::readGasRaw() {
  const uint8_t DT = config::pins::HX711_DOUT, SCK = config::pins::HX711_SCK;
  pinMode(DT, INPUT); pinMode(SCK, OUTPUT);
  digitalWrite(SCK, LOW);
  // NICHT blockierend warten: der HX711 meldet Bereitschaft mit DT=low. Ist er
  // nicht bereit, wird der Messwert verworfen - frueher wurde hier bis zu
  // 150 ms im Haupttask gewartet und ein Timeout als gasOffset_ (= 0 kg)
  // zurueckgegeben, also wie ein gueltiger Messwert weiterverarbeitet.
  if (digitalRead(DT)) { gasReadOk_ = false; return 0; }
  long v = 0;
  noInterrupts();
  for (int i = 0; i < 24; ++i) {
    digitalWrite(SCK, HIGH); delayMicroseconds(1);
    v = (v << 1) | (digitalRead(DT) & 1);
    digitalWrite(SCK, LOW); delayMicroseconds(1);
  }
  digitalWrite(SCK, HIGH); delayMicroseconds(1); digitalWrite(SCK, LOW);  // 25. Puls -> Gain 128
  interrupts();
  if (v & 0x800000L) v |= ~0xFFFFFFL;  // 24-bit Vorzeichen erweitern
  gasReadOk_ = true;
  return v;
}

void App::buildTelemetry(BleTelemetry& out) {
  memset(&out, 0, sizeof(out));
  out.version = CARAVAN_BLE_VERSION;
  strncpy(out.firmware, FIRMWARE_VERSION, sizeof(out.firmware) - 1);
  out.sensorFreeKb = ESP.getFreeHeap() / 1024.0F;  // Diagnose: freier Heap fuers Display
  out.levelLearnDeg = i2c_.lageGelernt() ? i2c_.lernGrad() : 0.0F;
  out.levelLearnRevision = i2c_.lernRevision();
  out.levelLearnState = i2c_.lernStatus();
  out.levelMotionDeg = i2c_.lernBewegungGrad();
  out.levelRequiredDeg = i2c_.lernMinimumGrad();

  if (demoEnabled_) {
    const float phase = millis() / 9000.0F;
    out.flags = BLE_FLAG_SIMULATION | BLE_FLAG_GAS_KNOWN | BLE_FLAG_DOOR_KNOWN;  // door closed
    out.online = BLE_ONLINE_BMS | BLE_ONLINE_VICTRON | BLE_ONLINE_TANK | BLE_ONLINE_BNO055 | BLE_ONLINE_BME280 | BLE_ONLINE_DS18B20;
    // Demo-Neigung bewusst kraeftig (+-60 mm), damit Keil/Deichsel-Anzeige im
    // Demo-Modus sichtbar ausschlaegt (ueber der 5-mm-Schwelle).
    out.rollMm = 60.0F * sinf(phase * 0.55F);
    out.pitchMm = 60.0F * cosf(phase * 0.47F);
    out.rawRollDeg = 1.5F * sinf(phase * 0.55F);   // ~60 mm auf ~2,3 m Spurweite
    out.rawPitchDeg = 1.5F * cosf(phase * 0.47F);
    out.vehicleLengthMm = i2c_.vehicleLengthMm();
    out.vehicleWidthMm = i2c_.vehicleWidthMm();
    out.insideC = 21.4F + 0.6F * sinf(phase * 0.25F);
    out.outsideC = 16.8F + 1.1F * sinf(phase * 0.18F);
    out.awningC = 18.2F + 0.8F * sinf(phase * 0.22F);
    const float percent = 68 + 4 * sinf(phase * 0.2F);
    out.waterPercent = percent;
    out.waterLiters = percent * water_.capacityLiters() / 100.0F;
    out.waterDistanceMm = 258;
    out.solarState = BLE_SOLAR_BULK;
    out.flags |= BLE_FLAG_BATT_DISCHARGING;
    out.pitchDeg = out.rawPitchDeg; out.rollDeg = out.rawRollDeg;
    out.humidity = 48.0F; out.pressure = 1017.2F;
    // BMS bleibt ECHT (Nutzerwunsch): reale Werte, nur faken wenn BMS offline.
    BatteryData bd; SensorStatus bdStatus;
    bms_.snapshot(bd, bdStatus);
    if (bdStatus.online && bd.voltage == bd.voltage /*!nan*/) {
      out.batteryV = bd.voltage; out.batterySoc = bd.soc; out.batteryA = bd.current;
      out.batteryPower = bd.power; out.batteryTemp = bd.temperature;
      out.cellMin = bd.cellMin; out.cellMax = bd.cellMax; out.cellDiff = bd.cellDiff;
      out.batteryCycles = bd.cycles; out.cellCount = bd.cellCount;
      out.reserved0 = bd.remainAh; out.reserved1 = bd.fullAh;  // Kapazitaet fuer Restlaufzeit
      out.flags &= ~BLE_FLAG_BATT_DISCHARGING;
      if (bd.charging) out.flags |= BLE_FLAG_BATT_CHARGING;
      if (bd.discharging) out.flags |= BLE_FLAG_BATT_DISCHARGING;
    } else {
      out.batteryV = 13.35F + 0.08F * sinf(phase);
      out.batterySoc = 78 + 2 * sinf(phase * 0.3F);
      out.batteryA = -3.8F + 1.2F * sinf(phase * 0.7F);
      out.batteryPower = out.batteryV * out.batteryA;
      out.batteryTemp = 27.4F;
      out.cellMin = 3.343F; out.cellMax = 3.351F; out.cellDiff = 0.008F;
      out.batteryCycles = 86; out.cellCount = 4;
      out.reserved1 = 100.0F; out.reserved0 = out.batterySoc;  // 100 Ah Demo -> remain ~ soc
    }
    out.solarW = 210 + 90 * fmaxf(0.0F, sinf(phase * 0.45F));
    out.solarA = 16.1F; out.solarPvV = 31.8F; out.solarBattV = 13.6F;
    // Gas im Demo-Modus: Waage wie bisher, Mopeka als durchlaufende Simulation
    // (nur hier, nie im Normalbetrieb), Aus -> nichts.
    const uint8_t demoGas = gasEffective();
    if (demoGas == GAS_SRC_MOPEKA || demoGas == GAS_SRC_SENSO4S) {
      BleGasReport g;
      buildGasReport(g);
      applyGasToTelemetry(out, g);
    } else if (demoGas == GAS_SRC_HX711) {
      out.gasPercent = 64 + 2 * sinf(phase * 0.15F);
      gasReportPct_ = out.gasPercent;
      gasReportKg_ = NAN;
    } else {
      out.flags &= ~BLE_FLAG_GAS_KNOWN;
    }
    return;
  }

  // Konsistente Kopien holen, statt auf Referenzen zu arbeiten, die der
  // BLE-Host-Task waehrend des Zusammenbaus unter uns veraendern kann.
  BatteryData battery; SensorStatus bmsStatus;
  bms_.snapshot(battery, bmsStatus);
  SolarData victronData; SensorStatus victronStatus;
  victronBle_.snapshot(victronData, victronStatus);
  // Victron-Quelle nach Prioritaet: Auto = BLE wenn online sonst VE.Direct.
  bool useBle;
  switch (victronPrio_) {
    case VICTRON_PRIO_VEDIRECT: useBle = false; break;
    case VICTRON_PRIO_BLE:      useBle = true;  break;
    default:                    useBle = victronStatus.online; break;  // Auto
  }
  const bool victronOnline =
      (victronPrio_ == VICTRON_PRIO_BLE)      ? victronStatus.online
    : (victronPrio_ == VICTRON_PRIO_VEDIRECT) ? veDirect_.status.online
    : (victronStatus.online || veDirect_.status.online);
  const SolarData& solar = useBle ? victronData : veDirect_.data();
  const WaterData& water = water_.data();
  const ClimateData& inside = i2c_.climate();
  const ClimateData& outside = temperatures_.climate();
  const LevelData& level = i2c_.level();

  out.pitchMm = level.pitchMm;
  out.rollMm = level.rollMm;
  out.rawPitchDeg = level.rawPitchDegrees;
  out.rawRollDeg = level.rawRollDegrees;
  out.pitchDeg = level.pitchDegrees;
  out.rollDeg = level.rollDegrees;
  out.vehicleLengthMm = i2c_.vehicleLengthMm();
  out.vehicleWidthMm = i2c_.vehicleWidthMm();
  out.insideC = inside.inside;
  out.outsideC = outside.outside;
  out.awningC = outside.awning;
  out.humidity = inside.humidity;
  out.pressure = inside.pressure;
  out.waterLiters = water.liters;
  out.waterPercent = water.percent;
  out.waterDistanceMm = water.distanceMm;
  out.batteryV = battery.voltage;
  out.batterySoc = battery.soc;
  out.batteryA = battery.current;
  out.batteryPower = battery.power;
  out.batteryTemp = battery.temperature;
  out.cellMin = battery.cellMin;
  out.cellMax = battery.cellMax;
  out.cellDiff = battery.cellDiff;
  out.batteryCycles = battery.cycles;
  out.cellCount = battery.cellCount;
  out.reserved0 = battery.remainAh; out.reserved1 = battery.fullAh;  // Kapazitaet fuer Restlaufzeit
  out.solarW = solar.power;
  out.solarA = solar.current;
  out.solarPvV = solar.pvVoltage;
  out.solarBattV = solar.batteryVoltage;
  out.solarState = mapSolarState(solar.state);
  // Abtastintervall respektieren (config::gas::SAMPLE_MS) statt bei jedem
  // Telemetriepaket zu messen.
  // Die Waage haengt nur noch an der Modulmaske, nicht mehr an einem
  // Uebersetzungsschalter: sonst muesste man zum Nachruesten den Quelltext
  // aendern und neu bauen.
  const uint8_t gasSrc = gasEffective();
  const bool hx = gasSrc == GAS_SRC_HX711;
  gasReportPct_ = gasReportKg_ = NAN;
  if (hx &&
      millis() - lastGasSampleAt_ >= config::gas::SAMPLE_MS) {
    lastGasSampleAt_ = millis();
    const long raw = readGasRaw();
    if (gasReadOk_) gasLastRaw_ = raw;
    // Ohne Kalibrierung ist der Rohwert nicht in Kilogramm umrechenbar. Der
    // Platzhalter 1.0 zaehlt ausdruecklich nicht als kalibriert.
    gasValueValid_ = gasReadOk_ && gasScale_ != 0.0F && gasScale_ != 1.0F;
  }
  // Rohwert immer mitschicken, auch unkalibriert - nur so laesst sich die Waage
  // am Display einrichten, ohne den Serienmonitor anzuschliessen.
  if (hx) out.gasRaw = static_cast<float>(gasLastRaw_);
  out.gasScale = gasScale_;   // Beleg fuer das Display, ob kalibriert wurde
  if (hx && gasValueValid_) {
    const long raw = gasLastRaw_;
    const float totalKg = (raw - gasOffset_) / gasScale_;  // Gesamtgewicht auf der Waage
    float gasKg = totalKg - gasBottleTareKg_;                            // abzgl. Flaschen-Leergewicht
    if (gasKg < 0) gasKg = 0;
    out.gasKg = gasKg;
    out.gasPercent = gasCapacityKg_ > 0 ? (gasKg / gasCapacityKg_) * 100.0F : 0;
    if (out.gasPercent > 100) out.gasPercent = 100;
    out.flags |= BLE_FLAG_GAS_KNOWN | BLE_FLAG_GASKG_KNOWN;
    gasReportPct_ = out.gasPercent;
    gasReportKg_ = gasKg;
  } else {
    // Kein gueltiger Messwert: gasKnown bleibt 0, die Anzeige zeigt einen
    // Platzhalter statt "0 %". Gilt auch bei unkalibrierter Waage
    // (CAL_SCALE == 1.0 ist der Auslieferungs-Platzhalter).
    out.gasPercent = 0;
  }
  if (gasSrc == GAS_SRC_MOPEKA || gasSrc == GAS_SRC_SENSO4S) {
    BleGasReport g;
    buildGasReport(g);
    applyGasToTelemetry(out, g);
  }

  // Online-Bits nur fuer aktive Module (deaktivierte melden offline).
  if ((modulesMask_ & MOD_BMS) && bmsStatus.online) out.online |= BLE_ONLINE_BMS;
  if ((modulesMask_ & MOD_VICTRON) && victronOnline) out.online |= BLE_ONLINE_VICTRON;
  // Warum ein Modul keine Daten liefert, damit das Display beim Zuordnen den Grund nennen kann.
  if ((modulesMask_ & MOD_BMS) && !bmsStatus.online) out.bmsDiag = bmsStatus.diag;
  if ((modulesMask_ & MOD_VICTRON) && !victronOnline && victronPrio_ != VICTRON_PRIO_VEDIRECT) out.solarDiag = victronStatus.diag;
  if ((modulesMask_ & MOD_WATER) && water_.status.online) out.online |= BLE_ONLINE_TANK;
  if ((modulesMask_ & MOD_LEVEL) && i2c_.levelStatus.online) out.online |= BLE_ONLINE_BNO055;
  if ((modulesMask_ & MOD_INSIDE) && i2c_.bmeStatus.online) out.online |= BLE_ONLINE_BME280;
  if ((modulesMask_ & (MOD_OUTSIDE | MOD_AWNING)) && temperatures_.status.online) out.online |= BLE_ONLINE_DS18B20;
  if (battery.charging) out.flags |= BLE_FLAG_BATT_CHARGING;
  if (battery.discharging) out.flags |= BLE_FLAG_BATT_DISCHARGING;
}

void App::publishTelemetry() {
  if (!telemetryChar_) return;
  BleTelemetry telemetry;
  buildTelemetry(telemetry);
  telemetryChar_->setValue(reinterpret_cast<uint8_t*>(&telemetry), sizeof(telemetry));
  telemetryChar_->notify();
  publishGas();
  publishCo2();
}

// ---- Gas-Quelle: Aus / HX711 / Mopeka -----------------------------------------

void App::setMopekaTarget(const uint8_t mac[6]) {
  portENTER_CRITICAL(&mopekaMux_);
  memcpy(mopekaMac_, mac, 6);
  mopeka_.setTarget(mac);
  portEXIT_CRITICAL(&mopekaMux_);
}

void App::setSenso4sTarget(const uint8_t mac[6]) {
  memcpy(senso4sMac_, mac, 6);
  senso4s_.setTarget(mac);
}

// Aus dem Scan-Observer (BLE-Host-Task): nur den Rundruf des gewaehlten Senso4s merken.
void App::feedSenso4s(NimBLEAdvertisedDevice* device) {
  if (gasReaderDisplay_ || gasEffective() != GAS_SRC_SENSO4S) return;
  senso4s_.onAdvertisement(device);
}

// Aus dem Scan-Observer (BLE-Host-Task): nur Herstellerdaten mit der Mopeka-ID,
// nur vom gewaehlten Sensor. Andere Mopeka in Reichweite werden ignoriert.
void App::feedMopeka(NimBLEAdvertisedDevice* device) {
  if (!device || gasReaderDisplay_ || gasEffective() != GAS_SRC_MOPEKA || !device->haveManufacturerData()) return;
  const std::string m = device->getManufacturerData();
  if (m.size() != mopeka::kMessageLength) return;
  uint8_t mac[6];
  if (!parseMac(device->getAddress().toString().c_str(), mac)) return;
  const int rssi = device->getRSSI();
  portENTER_CRITICAL(&mopekaMux_);
  mopeka_.feed(mac, reinterpret_cast<const uint8_t*>(m.data()), m.size(),
               static_cast<int8_t>(rssi), millis());
  portEXIT_CRITICAL(&mopekaMux_);
}

void App::buildGasReport(BleGasReport& g) {
  memset(&g, 0, sizeof(g));
  g.version = CARAVAN_BLE_VERSION;
  g.ageS = 0xFFFF;
  g.heightMm = g.percent = g.kg = NAN;
  g.emptyMm = mopekaEmptyMm_;
  g.fullMm = mopekaFullMm_;
  g.fillKg = gasCapacityKg_;
  const uint8_t src = gasEffective();
  g.source = src;
  if (src == GAS_SRC_HX711) {
    if (gasScale_ != 0.0F && gasScale_ != 1.0F) g.flags |= GAS_FLAG_CALIBRATED;
    g.percent = gasReportPct_;
    g.kg = gasReportKg_;
    if (isfinite(gasReportPct_)) g.flags |= GAS_FLAG_VALID;
    if (demoEnabled_) g.flags |= GAS_FLAG_SIMULATION;
    return;
  }
  if (src == GAS_SRC_SENSO4S) {
    // Der Sensor rechnet selbst in Prozent und sendet alles im Rundruf - deshalb gilt
    // er immer als "kalibriert". Die Bedeutung der Felder steht in BleLink.h.
    g.heightMm = NAN;
    g.emptyMm = g.fullMm = NAN;
    g.sensorMilliV = 0xFFFF;
    const Senso4sClient::OpInfo op = senso4s_.opInfo();
    g.reserved = static_cast<uint8_t>((op.last & 0x0F) | ((op.seq & 0x03) << 4) |
                                      (op.busy ? SENSO4S_BUSY_BIT : 0));
    if (op.configKnown) {
      g.emptyMm = op.config.emptyKg;
      g.fullMm = op.config.capacityKg;
      g.fillKg = op.config.capacityKg;     // maßgeblich ist, was der Sensor selbst hat
      g.tempC = static_cast<int8_t>(op.config.usage);   // Nutzung laut Konfiguration (1..5)
    }
    if (demoEnabled_) {
      const float t = millis() / 1000.0F;
      const float ph = fmodf(t, 240.0F) / 240.0F;
      const float tri = ph < 0.5F ? ph * 2.0F : (1.0F - ph) * 2.0F;
      g.flags = GAS_FLAG_VALID | GAS_FLAG_CALIBRATED | GAS_FLAG_SIMULATION |
                GAS_FLAG_PAIRED | GAS_FLAG_SEEN;
      g.rssi = -66;
      g.ageS = 1;
      g.percent = 8.0F + 92.0F * tri;
      g.kg = g.percent / 100.0F * g.fillKg;
      g.quality = 0;
      g.sensorMilliV = static_cast<uint16_t>(100.0F - 70.0F * tri);
      g.hardwareId = static_cast<uint8_t>(3 | (1 << 3) | (((tri > 0.8F) ? 2 : 0) << 4));  // PLUS, Caravanning
      return;
    }
    const senso4s::State::Snapshot s = senso4s_.snapshot();
    g.flags |= GAS_FLAG_CALIBRATED;
    if (senso4s_.hasTarget()) g.flags |= GAS_FLAG_PAIRED;
    if (s.seen) {
      g.flags |= GAS_FLAG_SEEN;
      g.rssi = s.rssi;
      g.quality = static_cast<uint8_t>(s.reading.status);
      g.sensorMilliV = s.reading.batteryPct;
      g.hardwareId = static_cast<uint8_t>((s.reading.usage & 0x07) | (s.reading.plus ? 0x08 : 0) |
                                          ((s.reading.warn & 0x07) << 4));
      if (s.fresh) g.ageS = static_cast<uint16_t>(s.ageMs / 1000UL > 0xFFFEUL ? 0xFFFEUL : s.ageMs / 1000UL);
    }
    if (s.valid) {
      g.flags |= GAS_FLAG_VALID;
      g.percent = static_cast<float>(s.percent);
      g.kg = g.percent / 100.0F * g.fillKg;
    }
    return;
  }
  if (src != GAS_SRC_MOPEKA) return;

  const bool kalibriert = mopekaFullMm_ > mopekaEmptyMm_ + 1.0F;
  if (demoEnabled_) {
    // Simulation: durchlaufender Fuellstand und eine Batterie, die in den
    // Warnbereich sinkt. Nur im Demo-Modus - der ist nie im Normalbetrieb aktiv.
    const float t = millis() / 1000.0F;
    const float ph = fmodf(t, 240.0F) / 240.0F;
    const float tri = ph < 0.5F ? ph * 2.0F : (1.0F - ph) * 2.0F;
    const float pct = 8.0F + 92.0F * tri;
    const float leer = 20.0F, voll = 220.0F;
    const float phB = fmodf(t, 300.0F) / 300.0F;
    g.flags = GAS_FLAG_VALID | GAS_FLAG_CALIBRATED | GAS_FLAG_SIMULATION |
              GAS_FLAG_PAIRED | GAS_FLAG_SEEN;
    g.quality = 3;
    g.hardwareId = 0x03;
    g.tempC = static_cast<int8_t>(18.0F + 4.0F * sinf(t / 60.0F));
    g.rssi = -62;
    g.sensorMilliV = static_cast<uint16_t>(2950.0F - 650.0F * phB);
    g.ageS = 1;
    g.emptyMm = leer; g.fullMm = voll;
    g.heightMm = leer + pct / 100.0F * (voll - leer);
    g.percent = pct;
    g.kg = pct / 100.0F * g.fillKg;
    return;
  }

  mopeka::State::Snapshot s;
  bool paired;
  portENTER_CRITICAL(&mopekaMux_);
  paired = mopeka_.hasTarget();
  s = mopeka_.snapshot(millis());
  portEXIT_CRITICAL(&mopekaMux_);
  if (paired) g.flags |= GAS_FLAG_PAIRED;
  if (kalibriert) g.flags |= GAS_FLAG_CALIBRATED;
  if (s.seen) {
    g.flags |= GAS_FLAG_SEEN;
    g.quality = s.quality;
    g.hardwareId = s.hardwareId;
    g.tempC = s.tempC;
    g.rssi = s.rssi;
    g.sensorMilliV = static_cast<uint16_t>(s.batteryV * 1000.0F);
  }
  if (s.valid) {
    g.flags |= GAS_FLAG_VALID;
    g.heightMm = s.heightMm;
    g.ageS = static_cast<uint16_t>(s.ageMs / 1000UL > 0xFFFEUL ? 0xFFFEUL : s.ageMs / 1000UL);
    if (kalibriert) {
      g.percent = mopeka::percentFromHeight(s.heightMm, mopekaEmptyMm_, mopekaFullMm_);
      if (isfinite(g.percent)) g.kg = g.percent / 100.0F * g.fillKg;
    }
  }
}

// Die bisherigen Telemetriefelder bleiben die gemeinsame Sprache: Prozent und
// Kilogramm kommen fuer BEIDE Quellen dort an, "bekannt" nur bei gueltigem Wert.
void App::applyGasToTelemetry(BleTelemetry& out, const BleGasReport& gas) {
  if ((gas.flags & GAS_FLAG_VALID) && isfinite(gas.percent) && isfinite(gas.kg)) {
    out.gasPercent = gas.percent;
    out.gasKg = gas.kg;
    out.flags |= BLE_FLAG_GAS_KNOWN | BLE_FLAG_GASKG_KNOWN;
  } else {
    out.gasPercent = 0;
    out.gasKg = 0;
    out.flags &= ~(BLE_FLAG_GAS_KNOWN | BLE_FLAG_GASKG_KNOWN);
  }
}

void App::publishCo2() {
  if (!co2Char_) return;
  BleCo2 r;
  co2_.report(r);
  co2Char_->setValue(reinterpret_cast<uint8_t*>(&r), sizeof(r));
  co2Char_->notify();
}

void App::tickCo2() {
  if (co2ConfigReq_) {
    co2ConfigReq_ = false;
    preferences_.putUChar("co2Mode", co2Mode_);
    preferences_.putUChar("co2Asc", co2Asc_);
    co2_.configure(co2Mode_ == 1, co2Asc_ != 0);
  }
  if (co2CalibrateReq_) { const uint16_t ppm = co2CalibrateReq_; co2CalibrateReq_ = 0; co2_.calibrate(ppm); }
  // Kompensation mit dem gemessenen Luftdruck am Ort (nicht auf Meereshoehe umgerechnet).
  co2_.tick(i2c_.bmeStatus.online ? i2c_.climate().pressure : 0.0F);
  if (co2_.seq() != co2Seq_) { co2Seq_ = co2_.seq(); publishCo2(); }   // Rueckmeldung sofort
}

void App::publishGas() {
  if (!gasChar_) return;
  BleGasReport g;
  buildGasReport(g);
  gasChar_->setValue(reinterpret_cast<uint8_t*>(&g), sizeof(g));
  gasChar_->notify();
}

void App::refreshCalibrationChar() {
  if (!calibrationChar_) return;
  BleCalibration calibration;
  calibration.tankEmptyMm = water_.emptyMm();
  calibration.tankFullMm = water_.fullMm();
  calibration.tankCapacityL = water_.capacityLiters();
  calibration.vehicleLengthMm = i2c_.vehicleLengthMm();
  calibration.vehicleWidthMm = i2c_.vehicleWidthMm();
  calibrationChar_->setValue(reinterpret_cast<uint8_t*>(&calibration), sizeof(calibration));
}

void App::applyCalibration(const uint8_t* data, size_t length) {
  if (length != sizeof(BleCalibration)) return;
  BleCalibration calibration;
  memcpy(&calibration, data, sizeof(calibration));
  // Erst BEIDE Teilbereiche pruefen, dann gemeinsam uebernehmen. Vorher wurden
  // die Rueckgabewerte der Validatoren verworfen: der Tank konnte abgelehnt und
  // die Fahrzeugmasse trotzdem uebernommen werden - und das Display meldete
  // beides als gespeichert.
  const bool tankOk = WaterTank::calibrationValid(
      calibration.tankEmptyMm, calibration.tankFullMm, calibration.tankCapacityL);
  const bool dimOk = I2cSensors::dimensionsValid(
      calibration.vehicleLengthMm, calibration.vehicleWidthMm);
  if (tankOk && dimOk) {
    water_.setCalibration(calibration.tankEmptyMm, calibration.tankFullMm, calibration.tankCapacityL);
    i2c_.setDimensions(calibration.vehicleLengthMm, calibration.vehicleWidthMm);
    Serial.println("Calibration updated via BLE");
  } else {
    Serial.printf("Calibration REJECTED via BLE (tank=%s, dimensions=%s)\n",
                  tankOk ? "ok" : "invalid", dimOk ? "ok" : "invalid");
  }
  // In JEDEM Fall die tatsaechlich gespeicherten Werte zurueckschreiben - das
  // Display liest sie und erkennt daran, ob die Uebernahme geklappt hat.
  refreshCalibrationChar();
}

void App::handleCommand(const uint8_t* data, size_t length) {
  if (length < 1) return;
  const uint8_t opcode = data[0];
  switch (opcode) {
    case BLE_CMD_ZERO_LEVEL:
      i2c_.zeroLevel();
      refreshCalibrationChar();
      Serial.println("Level zeroed via BLE");
      break;
    case BLE_CMD_SET_DEMO:
      if (length >= 2) {
        demoEnabled_ = data[1] != 0;
        preferences_.putBool("demo", demoEnabled_);
        Serial.printf("Demo %s via BLE\n", demoEnabled_ ? "on" : "off");
      }
      break;
    case BLE_CMD_SET_VICTRON_KEY: {
      char key[40] = {0};
      const size_t keyLength = length - 1 < sizeof(key) - 1 ? length - 1 : sizeof(key) - 1;
      memcpy(key, data + 1, keyLength);
      if (victronBle_.setKey(String(key))) {
        preferences_.putString("vicKey", key);
        Serial.println("Victron key set via BLE");
      }
      break;
    }
    case BLE_CMD_SET_BMS_PASSWORD: {   // 6 ASCII-Zeichen; ohne Nutzdaten oder ungueltig = Werkspasswort
      char pw[8] = {0};
      if (length >= 2) { const size_t n = length - 1 < sizeof(pw) - 1 ? length - 1 : sizeof(pw) - 1; memcpy(pw, data + 1, n); }
      if (pw[0] && !jbdauth::validPassword(pw)) { Serial.println("BMS-Passwort ABGELEHNT (genau 6 sichtbare Zeichen)"); break; }
      preferences_.putString("bmsPw", pw);
      bms_.setPassword(pw);
      Serial.println(pw[0] ? "BMS-Passwort gesetzt" : "BMS-Passwort auf Werkseinstellung");
      break;
    }
    case BLE_CMD_SCAN_START:
      // NICHT hier starten (BLE-Host-Task-Kontext) -> nur Flag; tick() startet.
      if (length >= 2) { scanStartRole_ = data[1]; scanStartReq_ = true; }
      break;
    case BLE_CMD_SELECT_DEVICE:
      if (length >= 8) selectDevice(data[1], data + 2);
      break;
    case BLE_CMD_SET_DS18B20:
      // 1 Byte Rolle + 8 Byte ROM. Die jeweils andere Zuordnung bleibt stehen.
      if (length >= 10) {
        uint8_t aussen[8], vorzelt[8];
        memcpy(aussen, temperatures_.assignedOutside(), 8);
        memcpy(vorzelt, temperatures_.assignedAwning(), 8);
        uint8_t* ziel = data[1] == DS_ROLE_AWNING ? vorzelt : aussen;
        memcpy(ziel, data + 2, 8);
        temperatures_.setAssignment(aussen, vorzelt);
        preferences_.putBytes("dsOut", aussen, 8);
        preferences_.putBytes("dsAwn", vorzelt, 8);
        Serial.printf("DS18B20 zugeordnet: Rolle %u\n", data[1]);
      }
      break;
    case BLE_CMD_GAS_CALIBRATE: {
      // Auf der Waage liegt ein bekanntes Gewicht (Flasche inklusive Inhalt).
      // Daraus ergibt sich, wie viele Rohwerte ein Kilogramm sind.
      if (length < 5) break;
      float referenzKg = 0;
      memcpy(&referenzKg, data + 1, sizeof(float));
      const long raw = readGasRaw();
      if (!gasReadOk_) { Serial.println("Gas-Kalibrierung: HX711 antwortet nicht"); break; }
      if (referenzKg < 0.5F) { Serial.println("Gas-Kalibrierung: Referenz zu klein"); break; }
      const float spanne = static_cast<float>(raw - gasOffset_);
      if (fabsf(spanne) < 1000.0F) { Serial.println("Gas-Kalibrierung: kaum Unterschied zur Tara"); break; }
      gasScale_ = spanne / referenzKg;
      preferences_.putFloat("gasScale", gasScale_);
      Serial.printf("Gas kalibriert: %.1f Rohwerte je kg (roh=%ld, Tara=%ld)\n",
                    gasScale_, raw, gasOffset_);
      break;
    }
    case BLE_CMD_LEVEL_LEARN: {
      if (length < 2 || data[1] > 8) break;
      portENTER_CRITICAL(&levelCommandMux_);
      pendingLevelCommand_ = data[1];
      portEXIT_CRITICAL(&levelCommandMux_);
      break;
    }
    case BLE_CMD_CO2_CONFIG:
      if (length >= 3 && data[1] <= 1 && data[2] <= 1) { co2Mode_ = data[1]; co2Asc_ = data[2]; co2ConfigReq_ = true; }
      break;
    case BLE_CMD_CO2_CALIBRATE:
      if (length >= 3) co2CalibrateReq_ = static_cast<uint16_t>(data[1] | (data[2] << 8));
      break;
    case BLE_CMD_FACTORY_RESET:
      // Alles loeschen und neu starten. Absichtlich OHNE Rueckmeldung: die
      // Verbindung bricht ohnehin ab, und das Display setzt sich unmittelbar
      // danach selbst zurueck. Reihenfolge dort: erst dieses Kommando, dann
      // der eigene Speicher - solange die Verbindung noch steht.
      // ALLE drei Namensraeume, nicht nur der eigene: der Nullpunkt der
      // Wasserwaage liegt in "level-zero", die Tankmasse in "tank-cal". Ohne
      // sie waere es kein Zuruecksetzen, sondern ein halbes - und man wuerde es
      // erst merken, wenn die alte Kalibrierung wieder auftaucht.
      Serial.println("Werkseinstellungen: Sensorspeicher wird geloescht");
      preferences_.clear();
      preferences_.end();
      i2c_.clearStored();
      water_.clearStored();
      NimBLEDevice::deleteAllBonds();
      Serial.flush();
      delay(200);
      ESP.restart();
      break;
    case BLE_CMD_CLEAR_DEVICE:
      if (length >= 2) clearDevice(data[1]);
      break;
    case BLE_CMD_GAS_TARE:  // Waage leer -> aktuellen Rohwert als Nullpunkt speichern
      gasOffset_ = readGasRaw();
      preferences_.putLong("gasOff", gasOffset_);
      Serial.printf("Gas-Tara gesetzt: offset=%ld\n", gasOffset_);
      break;
    case BLE_CMD_GAS_SET_BOTTLE:  // 8 Byte: float Leergewicht + float Kapazitaet
      if (length >= 9) {
        // Leergewicht < 0 heisst "unveraendert lassen": die Mopeka-Einstellung
        // kennt nur das Fuellgewicht und darf die Tara der Waage nicht ueberschreiben.
        float tare, kapazitaet;
        memcpy(&tare, data + 1, 4);
        memcpy(&kapazitaet, data + 5, 4);
        if (isfinite(tare) && tare >= 0.0F) gasBottleTareKg_ = tare;
        if (isfinite(kapazitaet) && kapazitaet > 0.0F) gasCapacityKg_ = kapazitaet;
        preferences_.putFloat("gasTare", gasBottleTareKg_);
        preferences_.putFloat("gasCap", gasCapacityKg_);
        Serial.printf("Gas-Flasche: Leer=%.2fkg Kapazitaet=%.2fkg\n", (double)gasBottleTareKg_, (double)gasCapacityKg_);
      }
      break;
    case BLE_CMD_SET_MODULES:  // 2 Byte: uint16 Aktiv-Maske
      if (length >= 3) {
        modulesMask_ = (uint16_t)(data[1] | (data[2] << 8));
        preferences_.putUShort("modMask", modulesMask_);
        // BMS bei Deaktivierung sofort pausieren (kein Reconnect), sonst wieder frei.
        if (!scanActive_) bms_.setSuspended(!(modulesMask_ & MOD_BMS));
        Serial.printf("Module-Maske via BLE: 0x%03X\n", modulesMask_);
      }
      break;
    case BLE_CMD_GAS_SOURCE:  // 1 Byte: GAS_SRC_* (0 = Aus)
      if (length >= 2 && data[1] <= GAS_SRC_SENSO4S) {
        if (data[1] == GAS_SRC_OFF) {
          modulesMask_ &= static_cast<uint16_t>(~MOD_GAS);
        } else {
          gasSource_ = data[1];
          preferences_.putUChar("gasSrc", gasSource_);
          modulesMask_ |= MOD_GAS;
        }
        preferences_.putUShort("modMask", modulesMask_);
        Serial.printf("Gas-Quelle via BLE: %u\n", (unsigned)data[1]);
      }
      break;
    case BLE_CMD_GAS_READER:  // 1 Byte: 0 = Sensorbox liest, 1 = Display liest
      if (length >= 2 && data[1] <= 1) {
        const bool display = data[1] == 1;
        if (display != gasReaderDisplay_) {
          gasReaderDisplay_ = display;
          preferences_.putUChar("gasRdr", display ? 1 : 0);
          Serial.printf("Gas-Funksensoren: %s liest mit\n", display ? "das Display" : "die Sensorbox");
        }
      }
      break;
    case BLE_CMD_SENSO4S_ACTION:  // 1 Byte Aktion (+ 9 Byte bei Schreiben)
      if (length >= 2 && gasEffective() == GAS_SRC_SENSO4S) {
        bool angenommen = false;
        if (data[1] == 0) {
          angenommen = senso4s_.requestReadConfig();
        } else if (data[1] == 1 && length >= 11) {
          senso4s::Config c;
          memcpy(&c.emptyKg, data + 2, 4);
          memcpy(&c.capacityKg, data + 6, 4);
          c.usage = data[10];
          angenommen = senso4s_.requestWriteConfig(c);
        } else if (data[1] == 2) {
          angenommen = senso4s_.requestZero();
        }
        Serial.printf("Senso4s-Aktion %u: %s\n", (unsigned)data[1], angenommen ? "angenommen" : "abgelehnt");
      }
      break;
    case BLE_CMD_MOPEKA_CONFIG:  // 8 Byte: float leer(mm) + float voll(mm)
      if (length >= 9) {
        float leer, voll;
        memcpy(&leer, data + 1, 4);
        memcpy(&voll, data + 5, 4);
        // 0/0 ist erlaubt und heisst "nicht kalibriert"; sonst muss voll ueber leer liegen.
        const bool nullen = leer == 0.0F && voll == 0.0F;
        if (isfinite(leer) && isfinite(voll) && leer >= 0.0F && voll <= 2000.0F &&
            (nullen || voll > leer + 1.0F)) {
          mopekaEmptyMm_ = leer;
          mopekaFullMm_ = voll;
          preferences_.putFloat("mopEmp", leer);
          preferences_.putFloat("mopFull", voll);
          Serial.printf("Mopeka-Kalibrierung: leer=%.1f mm voll=%.1f mm\n", (double)leer, (double)voll);
        } else {
          Serial.println("Mopeka-Kalibrierung ABGELEHNT (voll muss ueber leer liegen)");
        }
      }
      break;
    case BLE_CMD_MOPEKA_MARK:  // 1 Byte: 0 = aktuelle Hoehe als LEER, 1 = als VOLL
      if (length >= 2) {
        mopeka::State::Snapshot s;
        portENTER_CRITICAL(&mopekaMux_);
        s = mopeka_.snapshot(millis());
        portEXIT_CRITICAL(&mopekaMux_);
        if (!s.valid) { Serial.println("Mopeka: keine gueltige Messung zum Uebernehmen"); break; }
        if (data[1] == 0) { mopekaEmptyMm_ = s.heightMm; preferences_.putFloat("mopEmp", mopekaEmptyMm_); }
        else              { mopekaFullMm_ = s.heightMm;  preferences_.putFloat("mopFull", mopekaFullMm_); }
        Serial.printf("Mopeka %s uebernommen: %.1f mm (leer=%.1f voll=%.1f)\n",
                      data[1] == 0 ? "LEER" : "VOLL", (double)s.heightMm,
                      (double)mopekaEmptyMm_, (double)mopekaFullMm_);
      }
      break;
    case BLE_CMD_SET_VICTRON_PRIO:  // 1 Byte: VICTRON_PRIO_*
      if (length >= 2) {
        victronPrio_ = data[1];
        preferences_.putUChar("vicPrio", victronPrio_);
        Serial.printf("Victron-Prio via BLE: %u\n", (unsigned)victronPrio_);
      }
      break;
    default:
      break;
  }
}

void App::collectScanCandidate(NimBLEAdvertisedDevice* device) {
  if (!scanActive_ || !device) return;
  uint8_t role = 0xFF;
  if (device->isAdvertisingService(JBD_SVC)) {
    role = BLE_DEV_BMS;
  } else if (Senso4sClient::looksLikeSenso4s(device)) {
    role = BLE_DEV_SENSO4S;
  } else if (device->haveManufacturerData()) {
    const std::string m = device->getManufacturerData();
    if (m.size() >= 2 && static_cast<uint8_t>(m[0]) == 0xE1 && static_cast<uint8_t>(m[1]) == 0x02) role = BLE_DEV_VICTRON;
    else {
      mopeka::Reading r;
      if (mopeka::decode(reinterpret_cast<const uint8_t*>(m.data()), m.size(), r) == mopeka::Result::Ok)
        role = BLE_DEV_MOPEKA;
    }
  }
  // Fallback fuer die BMS-Suche: benannte Geraete listen (JBD-Klone werben 0xff00
  // teils nur in der GATT-Tabelle). Apple-Rausch ist namenlos -> faellt raus.
  if (role == 0xFF && scanRole_ == BLE_DEV_BMS && device->haveName() && !device->getName().empty()) {
    role = BLE_DEV_BMS;
  }
  if (role != scanRole_) return;
  // Sicher erkannt heisst: die Kennung stand im Rundruf. Der Namens-Fallback
  // zaehlt nicht - er faengt auch Steckdosen und Fernseher ein.
  const bool streng = device->isAdvertisingService(JBD_SVC) || role == BLE_DEV_VICTRON ||
                      role == BLE_DEV_MOPEKA || role == BLE_DEV_SENSO4S;
  uint8_t mac[6];
  if (!parseMac(device->getAddress().toString().c_str(), mac)) return;
  const int8_t rssi = device->getRSSI();
  std::string name = device->haveName() ? device->getName() : std::string();
  if (name.empty() && role == BLE_DEV_MOPEKA) name = "Mopeka";
  if (name.empty() && role == BLE_DEV_SENSO4S) name = "Senso4s";

  // Nur das Eintragen unter Lock; der Notify-Versand passiert im Haupttask
  // (tick), damit hier keine blockierende BLE-Operation im kritischen
  // Abschnitt steht.
  portENTER_CRITICAL(&scanMux_);
  bool schonDa = false;
  for (uint8_t i = 0; i < scanReport_.count; ++i)
    if (memcmp(scanReport_.entries[i].mac, mac, 6) == 0) schonDa = true;
  const uint8_t kMax = sizeof(scanReport_.entries) / sizeof(scanReport_.entries[0]);
  if (!schonDa && scanReport_.count < kMax) {
    BleScanEntry& e = scanReport_.entries[scanReport_.count];
    memcpy(e.mac, mac, 6);
    e.rssi = rssi;
    e.role = role;
    scanStrict_[scanReport_.count] = streng;
    strncpy(e.name, name.c_str(), sizeof(e.name) - 1);
    e.name[sizeof(e.name) - 1] = '\0';
    scanReport_.count++;
    scanReportDirty_ = true;
  }
  portEXIT_CRITICAL(&scanMux_);
}

// Braucht ueberhaupt jemand einen passiven Scan?
//  - Victron liefert seine Werte AUSSCHLIESSLICH per Advertisement: solange das
//    Modul aktiv ist und eine Adresse gekoppelt wurde, muss regelmaessig
//    gelauscht werden. Das haengt jetzt NICHT mehr am BMS (Befund A15).
//  - Das BMS braucht den Scan nur, solange es sein Geraet sucht.
bool App::passiveScanNeeded() const {
  const bool victron = (modulesMask_ & MOD_VICTRON) && config::solar::BLE_ENABLED &&
                       victronBle_.address().length();
  // Mopeka sendet seine Werte ebenfalls nur per Rundruf - gelauscht wird, solange
  // die Quelle gewaehlt ist und ein Sensor ausgewaehlt wurde.
  const bool mopeka = (modulesMask_ & MOD_GAS) && !gasReaderDisplay_ && gasSource_ == GAS_SRC_MOPEKA &&
                      mopeka_.hasTarget();
  // Senso4s wirbt nur, ist aber nicht dauernd zu hoeren: gelauscht wird, wenn der
  // Abfragetakt faellig ist und der Rundruf noch fehlt (danach verbindet es kurz).
  const bool senso4s = (modulesMask_ & MOD_GAS) && !gasReaderDisplay_ && gasSource_ == GAS_SRC_SENSO4S &&
                       senso4s_.wantsScan();
  return victron || mopeka || senso4s || bms_.wantsScan();
}

// Nicht blockierender Scan-Dienst. Vorher wurde die blockierende
// NimBLEScan-Ueberladung benutzt: start(5,false) hielt den Haupttask fuenf
// Sekunden an - in dieser Zeit lief weder die VE.Direct- noch die Tank-UART
// weiter (RX-Ring 256 B, bei 19200 Baud nach ~133 ms voll) und die
// Telemetrie-Notification blieb aus.
void App::serviceScan() {
  const uint32_t now = millis();

  // Laufendes Fenster beenden lassen bzw. hart stoppen, wenn niemand mehr will.
  if (scanRunning_) {
    if (static_cast<int32_t>(now - scanEndsAt_) >= 0) {
      NimBLEScan* scan = NimBLEDevice::getScan();
      if (scan->isScanning()) scan->stop();
      noteScanFinished();
    }
    return;
  }
  if (static_cast<int32_t>(now - nextScanAt_) < 0) return;   // Pause laeuft

  // Manuelle Geraetesuche hat Vorrang und laeuft am Stueck.
  const bool manuell = scanActive_;
  if (!manuell && !passiveScanNeeded()) return;

  const uint32_t fensterMs = manuell ? 8000 : 3000;
  // Waehrend das BMS sein Geraet sucht, oefter hinsehen; sonst reicht ein
  // kurzes Fenster alle 15 s - Victron sendet mehrmals pro Sekunde.
  const uint32_t pauseMs = manuell ? 0 : (bms_.wantsScan() ? 5000 : 6000);   // vorher 15 s: Victron wurde zu selten gehoert

  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setActiveScan(manuell);   // nur bei der Suche aktiv (Namen erfragen)
  if (scan->isScanning()) scan->stop();
  scan->start(fensterMs / 1000, onScanFinished, false);   // NICHT blockierend
  scanRunning_ = true;
  scanEndsAt_ = now + fensterMs + 500;      // Sicherheitsreserve
  nextScanAt_ = now + fensterMs + pauseMs;
}

void App::noteScanFinished() {
  scanRunning_ = false;
  NimBLEDevice::getScan()->clearResults();   // sonst waechst der Ergebnisspeicher
}

void App::startDeviceScan(uint8_t role) {
  scanRole_ = role;
  portENTER_CRITICAL(&scanMux_);
  memset(scanReport_.entries, 0, sizeof(scanReport_.entries));
  scanReport_.count = 0;
  portEXIT_CRITICAL(&scanMux_);
  scanActive_ = true;
  scanEndAt_ = millis() + 8000;
  bms_.setSuspended(true);  // waehrend der manuellen Suche nicht selbst verbinden
  nextScanAt_ = 0;          // serviceScan() startet das Fenster sofort
  scanRunning_ = false;
  updateScanChar(true);
  Serial.printf("Manual BLE scan started (role=%u)\n", role);
}

void App::selectDevice(uint8_t role, const uint8_t* mac) {
  char macStr[18];
  macToString(mac, macStr);
  if (role == BLE_DEV_BMS) {
    preferences_.putString("bmsAddr", macStr);
    bms_.setTargetAddress(String(macStr));
  } else if (role == BLE_DEV_VICTRON) {
    preferences_.putString("vicAddr", macStr);
    victronBle_.setAddress(String(macStr));
  } else if (role == BLE_DEV_MOPEKA) {
    preferences_.putString("mopMac", macStr);
    setMopekaTarget(mac);
  } else if (role == BLE_DEV_SENSO4S) {
    preferences_.putString("senMac", macStr);
    setSenso4sTarget(mac);
  }
  updateScanChar(true);
  Serial.printf("Device selected: role=%u mac=%s\n", role, macStr);
}

void App::clearDevice(uint8_t role) {
  if (role == BLE_DEV_BMS) {
    preferences_.putString("bmsAddr", "");
    bms_.setTargetAddress("");
  } else if (role == BLE_DEV_VICTRON) {
    preferences_.putString("vicAddr", "");
    victronBle_.setAddress("");
  } else if (role == BLE_DEV_MOPEKA) {
    preferences_.putString("mopMac", "");
    const uint8_t keiner[6] = {0, 0, 0, 0, 0, 0};
    setMopekaTarget(keiner);
  } else if (role == BLE_DEV_SENSO4S) {
    preferences_.putString("senMac", "");
    const uint8_t keiner[6] = {0, 0, 0, 0, 0, 0};
    setSenso4sTarget(keiner);
  }
  updateScanChar(true);
  Serial.printf("Device cleared: role=%u\n", role);
}

// Meldet die am OneWire-Bus gefundenen Fuehler samt aktuellem Messwert. Geht
// ueber DIESELBE Charakteristik wie die BLE-Geraetesuche; das Feld "kind"
// unterscheidet die beiden Berichte.
void App::updateRomChar() {
  if (!scanChar_) return;
  BleRomReport bericht{};
  bericht.version = CARAVAN_BLE_VERSION;
  bericht.scanning = 0;
  bericht.kind = SCAN_KIND_DS18B20;
  // Die Abfrage selbst ist das Signal, dass der Zuordnungsdialog offen ist.
  temperatures_.hurry();
  const uint8_t gefunden = temperatures_.deviceCount();
  const uint8_t max = sizeof(bericht.entries) / sizeof(bericht.entries[0]);
  bericht.count = gefunden > max ? max : gefunden;
  for (uint8_t i = 0; i < bericht.count; ++i) {
    const uint8_t* rom = temperatures_.romAt(i);
    if (rom) memcpy(bericht.entries[i].rom, rom, 8);
    bericht.entries[i].tempC = temperatures_.tempAt(i);
  }
  memcpy(bericht.selectedOutside, temperatures_.assignedOutside(), 8);
  memcpy(bericht.selectedAwning, temperatures_.assignedAwning(), 8);
  scanChar_->setValue(reinterpret_cast<uint8_t*>(&bericht), sizeof(bericht));
  scanChar_->notify();
  Serial.printf("DS18B20-Liste gemeldet: %u Fuehler\n", bericht.count);
}

// Die Liste wird BEIM VERSAND aufbereitet, nicht im gesammelten Bestand:
//
// 1) Zweistufig: ist mindestens ein Geraet SICHER erkannt - Kennung stand im
//    Rundruf -, gehen die nur ueber den Namen geratenen nicht mit raus. Auf
//    einem Platz mit echten BMS steht dann kein Shelly und kein Fernseher in
//    der Liste. Ist nichts sicher erkannt, bleibt das weite Netz bestehen:
//    JBD-Nachbauten fuehren die Kennung teils nur in der GATT-Tabelle.
// 2) Nach Signalstaerke sortiert, weil nur sechs Eintraege Platz haben.
//
// Wichtig ist, dass das auf der KOPIE passiert und nicht im gesammelten
// Bestand. Wuerde man dort loeschen, kaeme ein spaeter erkanntes Geraet nicht
// mehr dazu - und ein zwischenzeitlich entferntes Geraet wuerde beim naechsten
// Rundruf wieder eingetragen, die Liste zappelte. So sieht der Nutzer schon
// WAEHREND der Suche nur noch die sicheren Treffer, sobald es welche gibt.
void App::updateScanChar(bool notify) {
  if (!scanChar_) return;
  BleScanReport kopie;
  bool streng[6];
  portENTER_CRITICAL(&scanMux_);
  scanReport_.version = CARAVAN_BLE_VERSION;
  scanReport_.scanning = scanActive_ ? 1 : 0;
  scanReport_.kind = SCAN_KIND_BLE;
  kopie = scanReport_;
  memcpy(streng, scanStrict_, sizeof(streng));
  portEXIT_CRITICAL(&scanMux_);

  const uint8_t kMax = sizeof(kopie.entries) / sizeof(kopie.entries[0]);
  if (kopie.count > kMax) kopie.count = kMax;
  bool habeSicheren = false;
  for (uint8_t i = 0; i < kopie.count; ++i) if (streng[i]) habeSicheren = true;
  if (habeSicheren) {
    uint8_t n = 0;
    for (uint8_t i = 0; i < kopie.count; ++i) {
      if (!streng[i]) continue;
      if (n != i) { kopie.entries[n] = kopie.entries[i]; streng[n] = true; }
      ++n;
    }
    kopie.count = n;
  }
  for (uint8_t i = 0; i + 1 < kopie.count; ++i) {          // Auswahlsortieren, max. 6
    uint8_t best = i;
    for (uint8_t j = i + 1; j < kopie.count; ++j)
      if (kopie.entries[j].rssi > kopie.entries[best].rssi) best = j;
    if (best != i) {
      const BleScanEntry tmp = kopie.entries[i];
      kopie.entries[i] = kopie.entries[best];
      kopie.entries[best] = tmp;
      const bool s = streng[i]; streng[i] = streng[best]; streng[best] = s;
    }
  }
  parseMac(bms_.targetAddress().c_str(), kopie.selectedBms);
  parseMac(victronBle_.address().c_str(), kopie.selectedVictron);
  if (gasSource_ == GAS_SRC_SENSO4S) {
    memcpy(kopie.selectedGas, senso4sMac_, 6);
  } else {
    portENTER_CRITICAL(&mopekaMux_);
    memcpy(kopie.selectedGas, mopekaMac_, 6);
    portEXIT_CRITICAL(&mopekaMux_);
  }
  scanChar_->setValue(reinterpret_cast<uint8_t*>(&kopie), sizeof(kopie));
  if (notify) scanChar_->notify();
}
