#include "JbdBms.h"

#include <string.h>
#include <string>
#include "Config.h"

namespace {
const NimBLEUUID JBD_SERVICE("0000ff00-0000-1000-8000-00805f9b34fb");
// Common JBD UART-over-BLE layout. Some modules swap these UUIDs; verify the concrete module.
const NimBLEUUID JBD_NOTIFY("0000ff01-0000-1000-8000-00805f9b34fb");
const NimBLEUUID JBD_COMMAND("0000ff02-0000-1000-8000-00805f9b34fb");
JbdBms* activeInstance = nullptr;
}

void JbdBms::begin() {
  if (!config::bms::ENABLED) { status.fail("disabled"); return; }
  NimBLEDevice::init("CaravanSensorESP");
  activeInstance = this;
  NimBLEDevice::setPower(ESP_PWR_LVL_P3);
  // Scan-Parameter und -Callbacks richtet App ein (gemeinsame Infrastruktur).
  status.fail("waiting for JBD BMS");
}

// Sucht dieses Modul gerade aktiv sein Geraet? Nur dann muss ueberhaupt
// gescannt werden - App fragt das ab, um den Scan-Duty-Cycle zu bestimmen.
bool JbdBms::wantsScan() const {
  if (!config::bms::ENABLED || suspended_) return false;
  if (client_ || candidateAddress_[0]) return false;           // schon verbunden/dabei
  if (targetAddress_.isEmpty()) return false;                  // nichts gekoppelt
  return static_cast<int32_t>(millis() - connectBlockedUntil_) >= 0;
}

// Wird aus dem BLE-Host-Task gerufen (App-Observer). Nur Kandidatenerkennung,
// keine Verbindungsarbeit - die passiert im Haupttask in tick().
void JbdBms::onAdvertisement(NimBLEAdvertisedDevice* device) {
  if (!wantsScan() || !device) return;
  const std::string address = device->getAddress().toString();
  if (strcasecmp(address.c_str(), targetAddress_.c_str()) != 0) return;
  portENTER_CRITICAL(&mux_);
  strncpy(candidateAddress_, address.c_str(), sizeof(candidateAddress_) - 1);
  candidateAddress_[sizeof(candidateAddress_) - 1] = '\0';
  portEXIT_CRITICAL(&mux_);
}

void JbdBms::snapshot(BatteryData& data, SensorStatus& st) const {
  portENTER_CRITICAL(&mux_);
  data = data_;
  st = status;
  portEXIT_CRITICAL(&mux_);
}

void JbdBms::setTargetAddress(const String& mac) {
  targetAddress_ = mac;
  candidateAddress_[0] = '\0';
  if (client_ && client_->isConnected()) client_->disconnect();  // -> tick verbindet neu
  lastActionAt_ = 0;
  connectFails_ = 0; connectBlockedUntil_ = 0;   // neue Auswahl -> Sperre aufheben
}

// Backoff nach Fehlversuchen: 2s, 4s, 8s ... max 60s. Verhindert die
// Dauerschleife auf einem erreichbaren, aber ungeeigneten Geraet.
void JbdBms::noteConnectFailure(const char* grund) {
  if (connectFails_ < 5) ++connectFails_;
  const uint32_t wartMs = 2000u << (connectFails_ - 1);   // 2,4,8,16,32 s
  connectBlockedUntil_ = millis() + (wartMs > 60000u ? 60000u : wartMs);
  candidateAddress_[0] = '\0';
  status.fail(grund);
  Serial.printf("JBD-Verbindung fehlgeschlagen (%s), naechster Versuch in %lu s\n",
                grund, (unsigned long)((connectBlockedUntil_ - millis()) / 1000));
}

void JbdBms::connectCandidate() {
  if (!candidateAddress_[0]) return;
  if (static_cast<int32_t>(millis() - connectBlockedUntil_) < 0) return;   // Sperre laeuft
  client_ = NimBLEDevice::createClient();
  client_->setClientCallbacks(this, false);
  if (!client_->connect(NimBLEAddress(std::string(candidateAddress_)))) {
    NimBLEDevice::deleteClient(client_);
    client_ = nullptr;
    noteConnectFailure("BMS BLE connect failed");
    return;
  }
  NimBLERemoteService* service = client_->getService(JBD_SERVICE);
  command_ = service ? service->getCharacteristic(JBD_COMMAND) : nullptr;
  notify_ = service ? service->getCharacteristic(JBD_NOTIFY) : nullptr;
  // ff02 vieler JBD-BMS (z. B. DP04S007) kann nur Write-OHNE-Bestaetigung
  // (WriteNoResponse) statt Write-mit-Bestaetigung -> beides akzeptieren.
  const bool canWriteCmd = command_ && (command_->canWrite() || command_->canWriteNoResponse());
  if (!command_ || !notify_ || !canWriteCmd || !notify_->canNotify() || !notify_->subscribe(true, notifyCallback, false)) {
    // Erreichbar, aber unbrauchbar (abweichende UUIDs bei manchen Klonen).
    // Ohne Sperre lief hier eine ununterbrochene Verbindungsschleife.
    command_ = nullptr; notify_ = nullptr;
    client_->disconnect();
    noteConnectFailure("JBD BLE UART service unavailable");
    return;
  }
  candidateAddress_[0] = '\0';
  connectFails_ = 0; connectBlockedUntil_ = 0;   // erfolgreich -> Sperre aufheben
  lastPollAt_ = 0;
  status.fail("connected; awaiting BMS data");
}

void JbdBms::onConnect(NimBLEClient*) {}
void JbdBms::onDisconnect(NimBLEClient*) {
  command_ = nullptr;
  notify_ = nullptr;
  status.fail("BMS disconnected");
  lastActionAt_ = millis();
}

void JbdBms::request(uint8_t command) {
  if (!command_) return;
  const uint16_t check = static_cast<uint16_t>(0U - command);
  const uint8_t request[] = {0xDD, 0xA5, command, 0x00, static_cast<uint8_t>(check >> 8), static_cast<uint8_t>(check), 0x77};
  // Query commands only; no BMS configuration or control writes are ever issued.
  command_->writeValue(request, sizeof(request), false);
}

void JbdBms::tick() {
  if (!config::bms::ENABLED) return;
  if (suspended_) return;  // App fuehrt gerade eine manuelle Geraetesuche durch
  if (client_ && !client_->isConnected()) {
    NimBLEDevice::deleteClient(client_);
    command_ = nullptr; notify_ = nullptr;   // Zeiger zeigen sonst auf Freigegebenes
    client_ = nullptr;
  }
  if (!client_) {
    // Gescannt wird nicht mehr hier - App betreibt den gemeinsamen Scan und
    // fuellt candidateAddress_ ueber onAdvertisement().
    if (candidateAddress_[0]) connectCandidate();
    return;
  }
  const uint32_t now = millis();
  if (now - lastPollAt_ >= config::bms::POLL_MS) {
    request(requestCellsNext_ ? 0x04 : 0x03);
    requestCellsNext_ = !requestCellsNext_;
    lastPollAt_ = now;
  }
  if (status.updatedAt && status.ageMs() > config::bms::OFFLINE_MS) status.fail("BMS data timeout");
}

void JbdBms::notifyCallback(NimBLERemoteCharacteristic*, uint8_t* bytes, size_t length, bool) {
  if (activeInstance) activeInstance->receive(bytes, length);
}

uint16_t JbdBms::be16(const uint8_t* value) { return (static_cast<uint16_t>(value[0]) << 8) | value[1]; }
int16_t JbdBms::signed16(const uint8_t* value) { return static_cast<int16_t>(be16(value)); }
uint16_t JbdBms::checksum(const uint8_t* bytes, size_t length) {
  uint16_t sum = 0;
  for (size_t index = 0; index < length; ++index) sum += bytes[index];
  return static_cast<uint16_t>(0U - sum);
}

// Laeuft im BLE-Host-Task. parseFrame() schreibt data_/status - deshalb den
// gesamten Auswertepfad unter denselben Spinlock stellen, den snapshot() nutzt.
void JbdBms::receive(const uint8_t* bytes, size_t length) {
  // Eine Notification, die allein schon groesser als der Puffer ist, laesst sich
  // nicht einsortieren: frameLength_ = 0 half hier nichts, weil danach trotzdem
  // length Bytes kopiert wurden. Solche Frames verwerfen (aktuell durch MTU 255
  // nicht erreichbar, aber die Grenze darf nicht an der MTU haengen).
  if (length == 0 || length > sizeof(frame_)) { frameLength_ = 0; return; }
  if (length > sizeof(frame_) - frameLength_) frameLength_ = 0;
  memcpy(frame_ + frameLength_, bytes, length);
  frameLength_ += length;
  portENTER_CRITICAL(&mux_);
  parseFrames();
  portEXIT_CRITICAL(&mux_);
}

void JbdBms::parseFrames() {
  while (frameLength_ >= 7) {
    size_t start = 0;
    while (start < frameLength_ && frame_[start] != 0xDD) ++start;
    if (start) { memmove(frame_, frame_ + start, frameLength_ - start); frameLength_ -= start; }
    if (frameLength_ < 7) return;
    const size_t total = 7 + frame_[3];
    if (total > sizeof(frame_) || frameLength_ < total) return;
    if (frame_[total - 1] != 0x77) { memmove(frame_, frame_ + 1, --frameLength_); continue; }
    parseFrame(frame_, total);
    memmove(frame_, frame_ + total, frameLength_ - total);
    frameLength_ -= total;
  }
}

void JbdBms::parseFrame(const uint8_t* frame, size_t length) {
  const uint8_t payloadLength = frame[3];
  const uint16_t actual = be16(frame + 4 + payloadLength);
  const uint16_t fullCheck = checksum(frame + 1, 3 + payloadLength);
  const uint16_t payloadCheck = checksum(frame + 2, 2 + payloadLength);
  if (frame[2] != 0 || (actual != fullCheck && actual != payloadCheck)) { status.fail("invalid JBD frame"); return; }
  const uint8_t* payload = frame + 4;
  if (frame[1] == 0x03 && payloadLength >= 23) {
    // Standard-JBD-0x03-Layout (per Live-Probe am BOH-KT-176/DP04S007 verifiziert):
    // 0-1 Spannung(10mV) · 2-3 Strom(10mA,signed) · 4-5 Restkap · 6-7 Nennkap ·
    // 8-9 Zyklen · 10-11 Datum · 12-15 Balance · 16-17 Schutz · 18 SW-Ver ·
    // 19 RSOC(%) · 20 FET · 21 Zellzahl · 22 NTC-Zahl · 23.. NTC-Temps(0.1K).
    data_.voltage = be16(payload) / 100.0F;
    data_.current = signed16(payload + 2) / 100.0F;
    data_.power = data_.voltage * data_.current;
    data_.remainAh = be16(payload + 4) / 100.0F;   // Restkapazitaet (10 mAh -> Ah)
    data_.fullAh = be16(payload + 6) / 100.0F;      // Nennkapazitaet (10 mAh -> Ah)
    data_.cycles = be16(payload + 8);
    data_.soc = payload[19];
    const uint8_t fet = payload[20];
    data_.charging = fet & 0x01;
    data_.discharging = fet & 0x02;
    data_.cellCount = payload[21];
    const uint8_t ntcCount = payload[22];
    if (ntcCount && payloadLength >= 25) data_.temperature = (be16(payload + 23) - 2731) / 10.0F;
    status.success();
  } else if (frame[1] == 0x04 && payloadLength >= 2) {
    data_.cellMin = 99.0F; data_.cellMax = 0.0F;
    for (uint8_t offset = 0; offset + 1 < payloadLength; offset += 2) {
      const float voltage = be16(payload + offset) / 1000.0F;
      if (voltage < 1.5F || voltage > 5.0F) { status.fail("invalid cell voltage"); return; }
      data_.cellMin = min(data_.cellMin, voltage);
      data_.cellMax = max(data_.cellMax, voltage);
    }
    data_.cellDiff = data_.cellMax - data_.cellMin;
    status.success();
  }
}
