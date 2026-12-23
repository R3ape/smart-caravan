#include "Senso4s.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <string>
#include "BleLink.h"

namespace {
// Dienst und Merkmale laut Protokoll, siehe Senso4sDecode.h.
const NimBLEUUID kService("00007081-A20B-4D4D-A4DE-7F071DBBC1D8");
const NimBLEUUID kLevel("00007082-A20B-4D4D-A4DE-7F071DBBC1D8");
const NimBLEUUID kConfig("00007083-A20B-4D4D-A4DE-7F071DBBC1D8");
const NimBLEUUID kZero("00007086-A20B-4D4D-A4DE-7F071DBBC1D8");

constexpr uint8_t kConnectTimeoutS = 8;           // NimBLE-Arduino 1.4.3: Sekunden
constexpr uint32_t kZeroWaitMs = 10000;           // so lange darf der Nullabgleich dauern
constexpr uint32_t kHeardMaxAgeMs = 60UL * 1000UL;  // Rundruf hoechstens so alt, sonst "nicht gehoert"

// Meldung des Nullabgleichs (nur waehrend der kurzen Verbindung relevant).
volatile bool gZeroNotified = false;
volatile uint8_t gZeroResult = 0xFF;
void zeroNotifyCb(NimBLERemoteCharacteristic*, uint8_t* data, size_t length, bool) {
  if (data && length >= 1) { gZeroResult = data[0]; gZeroNotified = true; }
}

bool parseAddr(const char* s, uint8_t out[6]) {
  unsigned v[6];
  if (!s || sscanf(s, "%2x:%2x:%2x:%2x:%2x:%2x", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6) return false;
  for (int i = 0; i < 6; ++i) out[i] = static_cast<uint8_t>(v[i]);
  return true;
}

bool nameIsSenso4s(NimBLEAdvertisedDevice* d) {
  return d->haveName() && strcasecmp(d->getName().c_str(), "SENSO4S") == 0;
}
}  // namespace

struct Senso4sClient::TaskArg {
  Senso4sClient* self;
  Op op;
  NimBLEAddress address;
  senso4s::Config config;
};

bool Senso4sClient::looksLikeSenso4s(NimBLEAdvertisedDevice* device) {
  if (!device) return false;
  if (nameIsSenso4s(device)) return true;
  if (device->isAdvertisingService(NimBLEUUID(static_cast<uint16_t>(0x7081))) ||
      device->isAdvertisingService(kService)) return true;
  if (!device->haveManufacturerData()) return false;
  const std::string m = device->getManufacturerData();
  uint8_t addr[6];
  const std::string a = device->getAddress().toString();
  senso4s::Reading r;
  return parseAddr(a.c_str(), addr) &&
         senso4s::decode(reinterpret_cast<const uint8_t*>(m.data()), m.size(), addr, false, r) == senso4s::Result::Ok;
}

void Senso4sClient::setTarget(const uint8_t mac[6]) {
  char str[18] = "";
  bool any = false;
  for (int i = 0; i < 6; ++i) if (mac[i]) any = true;
  if (any) snprintf(str, sizeof(str), "%02x:%02x:%02x:%02x:%02x:%02x",
                    mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  portENTER_CRITICAL(&mux_);
  state_.setTarget(mac);
  strncpy(targetStr_, str, sizeof(targetStr_));
  targetStr_[sizeof(targetStr_) - 1] = '\0';
  addrKnown_ = false;
  info_.configKnown = false;
  configFresh_ = false;
  portEXIT_CRITICAL(&mux_);
}

bool Senso4sClient::hasTarget() const {
  portENTER_CRITICAL(&mux_);
  const bool t = state_.hasTarget();
  portEXIT_CRITICAL(&mux_);
  return t;
}

senso4s::State::Snapshot Senso4sClient::snapshot() const {
  portENTER_CRITICAL(&mux_);
  const senso4s::State::Snapshot s = state_.snapshot(millis());
  portEXIT_CRITICAL(&mux_);
  return s;
}

Senso4sClient::OpInfo Senso4sClient::opInfo() const {
  portENTER_CRITICAL(&mux_);
  OpInfo o = info_;
  o.busy = busy_ || pendingOp_ != OpNone;
  portEXIT_CRITICAL(&mux_);
  return o;
}

// Aus dem BLE-Host-Task: den Rundruf des gewaehlten Sensors auswerten. Nur das
// Eintragen unter Sperre; keine Verbindungsarbeit.
void Senso4sClient::onAdvertisement(NimBLEAdvertisedDevice* device) {
  if (!device || suspended_) return;
  char target[sizeof(targetStr_)];
  portENTER_CRITICAL(&mux_);
  memcpy(target, targetStr_, sizeof(target));   // setTarget() schreibt aus dem Haupttask
  portEXIT_CRITICAL(&mux_);
  if (!target[0]) return;
  const std::string address = device->getAddress().toString();
  if (strcasecmp(address.c_str(), target) != 0) return;
  if (!device->haveManufacturerData()) return;
  const std::string m = device->getManufacturerData();
  uint8_t addr[6];
  if (!parseAddr(address.c_str(), addr)) return;
  senso4s::Reading r;
  if (senso4s::decode(reinterpret_cast<const uint8_t*>(m.data()), m.size(), addr, nameIsSenso4s(device), r)
      != senso4s::Result::Ok) return;
  const int8_t rssi = static_cast<int8_t>(device->getRSSI());
  const NimBLEAddress full = device->getAddress();
  portENTER_CRITICAL(&mux_);
  state_.feed(r, rssi, millis());
  lastAddr_ = full;
  lastHeardMs_ = millis();
  addrKnown_ = true;
  portEXIT_CRITICAL(&mux_);
}

bool Senso4sClient::requestWriteConfig(const senso4s::Config& config) {
  if (!senso4s::configValid(config.emptyKg, config.capacityKg, config.usage)) return false;
  portENTER_CRITICAL(&mux_);
  const bool frei = !busy_ && pendingOp_ == OpNone && state_.hasTarget();
  if (frei) { pendingOp_ = OpWrite; pendingConfig_ = config; }
  portEXIT_CRITICAL(&mux_);
  return frei;
}
bool Senso4sClient::requestReadConfig() {
  portENTER_CRITICAL(&mux_);
  const bool frei = !busy_ && pendingOp_ == OpNone && state_.hasTarget();
  if (frei) pendingOp_ = OpRead;
  portEXIT_CRITICAL(&mux_);
  return frei;
}
bool Senso4sClient::requestZero() {
  portENTER_CRITICAL(&mux_);
  const bool frei = !busy_ && pendingOp_ == OpNone && state_.hasTarget();
  if (frei) pendingOp_ = OpZero;
  portEXIT_CRITICAL(&mux_);
  return frei;
}
bool Senso4sClient::takeConfigUpdate(senso4s::Config& out) {
  portENTER_CRITICAL(&mux_);
  const bool neu = configFresh_;
  if (neu) { out = info_.config; configFresh_ = false; }
  portEXIT_CRITICAL(&mux_);
  return neu;
}

void Senso4sClient::finish(uint8_t code, const senso4s::Config* config, uint8_t zeroWarn) {
  portENTER_CRITICAL(&mux_);
  info_.last = code;
  info_.zeroWarn = zeroWarn;
  ++info_.seq;
  if (config && code == SENSO4S_OP_OK) { info_.config = *config; info_.configKnown = true; configFresh_ = true; }
  portEXIT_CRITICAL(&mux_);
}

void Senso4sClient::tick() {
  if (suspended_ || busy_) return;
  Op op; senso4s::Config cfg; NimBLEAddress address; bool heard;
  portENTER_CRITICAL(&mux_);
  op = pendingOp_;
  cfg = pendingConfig_;
  pendingOp_ = OpNone;
  heard = addrKnown_ && (millis() - lastHeardMs_) <= kHeardMaxAgeMs;
  address = lastAddr_;
  portEXIT_CRITICAL(&mux_);
  if (op == OpNone) return;
  if (!heard) {
    Serial.println("Senso4s: Aktion abgelehnt - Sensor seit einer Minute nicht gehoert");
    finish(SENSO4S_OP_NOT_HEARD, nullptr, 0);
    return;
  }
  // Eine eigene Aufgabe verbindet, damit der Haupttask nicht steht.
  auto* arg = new TaskArg{this, op, address, cfg};
  busy_ = true;
  if (xTaskCreate(taskEntry, "senso4s", 6144, arg, 1, nullptr) != pdPASS) {
    busy_ = false;
    delete arg;
    finish(SENSO4S_OP_FAILED, nullptr, 0);
    Serial.println("Senso4s: Aufgabe nicht startbar");
  }
}

void Senso4sClient::taskEntry(void* p) {
  TaskArg* arg = static_cast<TaskArg*>(p);
  Senso4sClient* self = arg->self;
  senso4s::Config config = arg->config;
  uint8_t zeroWarn = 0;
  const uint8_t code = self->runOp(arg->op, arg->address, config, zeroWarn);
  self->finish(code, &config, zeroWarn);
  delete arg;
  self->busy_ = false;
  vTaskDelete(nullptr);
}

// Eine kurze Verbindung: Merkmal suchen, Aktion ausfuehren, trennen.
uint8_t Senso4sClient::runOp(Op op, const NimBLEAddress& address, senso4s::Config& config, uint8_t& zeroWarn) {
  NimBLEClient* client = NimBLEDevice::createClient();
  if (!client) {   // alle Verbindungsplaetze belegt (Display + BMS + ...): spaeter erneut
    Serial.println("Senso4s: kein freier Verbindungsplatz");
    return SENSO4S_OP_BUSY_LINK;
  }
  client->setConnectTimeout(kConnectTimeoutS);
  uint8_t code = SENSO4S_OP_CONNECT_FAILED;
  if (client->connect(address)) {
    NimBLERemoteService* service = client->getService(kService);
    code = SENSO4S_OP_NO_SERVICE;
    if (service) {
      if (op == OpRead || op == OpWrite) {
        NimBLERemoteCharacteristic* ch = service->getCharacteristic(kConfig);
        if (ch && ch->canRead()) {
          code = SENSO4S_OP_REJECTED;
          if (op == OpWrite) {
            uint8_t bytes[5];
            senso4s::buildConfig(config, bytes);
            if (!(ch->canWrite() && ch->writeValue(bytes, sizeof(bytes), true))) {
              Serial.println("Senso4s: Konfiguration schreiben abgelehnt");
              ch = nullptr;
            }
          }
          if (ch) {   // lesen: auch nach dem Schreiben, das belegt, was der Sensor wirklich hat
            const NimBLEAttValue v = ch->readValue();
            senso4s::Config gelesen;
            if (senso4s::parseConfig(v.data(), v.size(), gelesen)) {
              config = gelesen;
              code = SENSO4S_OP_OK;
            } else {
              code = SENSO4S_OP_REJECTED;
            }
          }
        }
      } else if (op == OpZero) {
        NimBLERemoteCharacteristic* ch = service->getCharacteristic(kZero);
        if (ch && ch->canNotify() && ch->canWrite()) {
          gZeroNotified = false; gZeroResult = 0xFF;
          code = SENSO4S_OP_REJECTED;
          if (ch->subscribe(true, zeroNotifyCb)) {
            const uint8_t start = 0x01;
            if (ch->writeValue(&start, 1, true)) {
              const uint32_t until = millis() + kZeroWaitMs;
              while (!gZeroNotified && static_cast<int32_t>(millis() - until) < 0) vTaskDelay(pdMS_TO_TICKS(100));
              if (!gZeroNotified) code = SENSO4S_OP_TIMEOUT;
              else if (senso4s::zeroSucceeded(gZeroResult)) code = SENSO4S_OP_OK;
              else { zeroWarn = senso4s::zeroWarnBits(gZeroResult); code = SENSO4S_OP_ZERO_WARN; }
            }
            ch->unsubscribe();
          }
        }
      }
    }
    client->disconnect();
  } else {
    Serial.println("Senso4s: Verbindung fehlgeschlagen");
  }
  NimBLEDevice::deleteClient(client);
  return code;
}
