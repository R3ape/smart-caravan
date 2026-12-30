#include "JbdBms.h"
#include "BleLink.h"
#include "JbdWrite.h"

#include <string.h>
#include <string>
#include <stdarg.h>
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
  status.fail("waiting for JBD BMS", BMS_DIAG_NOT_SEEN);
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
void JbdBms::noteConnectFailure(const char* grund, uint8_t code) {
  if (connectFails_ < 5) ++connectFails_;
  const uint32_t wartMs = 2000u << (connectFails_ - 1);   // 2,4,8,16,32 s
  connectBlockedUntil_ = millis() + (wartMs > 60000u ? 60000u : wartMs);
  candidateAddress_[0] = '\0';
  status.fail(grund, code);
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
    noteConnectFailure("BMS BLE connect failed", BMS_DIAG_CONNECT_FAILED);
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
    noteConnectFailure("JBD BLE UART service unavailable", BMS_DIAG_NO_SERVICE);
    return;
  }
  candidateAddress_[0] = '\0';
  connectFails_ = 0; connectBlockedUntil_ = 0;   // erfolgreich -> Sperre aufheben
  lastPollAt_ = 0;
  unanswered_ = 0;
  rawNotifies_ = 0; writeOks_ = 0; writeFails_ = 0; securityTried_ = false;
  probed_ = false; firstRawLen_ = 0;
  authPhase_ = AUTH_IDLE; authResult_ = AUTHRES_NONE; authRxNew_ = false; authRetryReq_ = false;
  authAttempts_ = 0; authRetryAt_ = 0; authTrailLen_ = 0; authTrail_[0] = '\0';
  status.fail("connected; awaiting BMS data", BMS_DIAG_NO_ANSWER);
}

void JbdBms::onConnect(NimBLEClient*) {}
void JbdBms::onDisconnect(NimBLEClient*) {
  command_ = nullptr;
  notify_ = nullptr;
  status.fail("BMS disconnected", BMS_DIAG_DISCONNECTED);
  lastActionAt_ = millis();
}

bool JbdBms::request(uint8_t command, bool withResponse) {
  if (!command_) return false;
  const uint16_t check = static_cast<uint16_t>(0U - command);
  const uint8_t request[] = {0xDD, 0xA5, command, 0x00, static_cast<uint8_t>(check >> 8), static_cast<uint8_t>(check), 0x77};
  // Query commands only; no BMS configuration or control writes are ever issued.
  return command_->writeValue(request, sizeof(request), withResponse);
}

// Ohne gueltige Antwort sagt der Zaehlerstand, woran es liegt: Schreiben abgelehnt, es kommen Daten in
// einem anderen Format, oder das BMS schweigt ganz.
void JbdBms::refineDiag() {
  if (status.online || status.diag != BMS_DIAG_NO_ANSWER || unanswered_ < 3) return;
  uint8_t grund = BMS_DIAG_NO_ANSWER;
  if (writeOks_ == 0 && writeFails_ > 0) grund = BMS_DIAG_WRITE_REFUSED;
  else if (rawNotifies_ > 0) grund = BMS_DIAG_OTHER_DATA;
  if (grund == status.diag) return;
  portENTER_CRITICAL(&mux_);
  status.diag = grund;
  portEXIT_CRITICAL(&mux_);
  Serial.printf("JBD: keine Antwort, Grund %u (Schreiben ok %lu / abgelehnt %lu, Benachrichtigungen %lu)\n",
                (unsigned)grund, (unsigned long)writeOks_, (unsigned long)writeFails_, (unsigned long)rawNotifies_);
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
  if (authRetryReq_) {   // neues Passwort eingegeben: Anmeldung von vorn
    authRetryReq_ = false; authAttempts_ = 0; authRetryAt_ = 0;
    startAuth();
    return;
  }
  if (authRetryAt_ && static_cast<int32_t>(now - authRetryAt_) >= 0) { authRetryAt_ = 0; startAuth(); return; }   // zweiter Versuch
  if (authPhase_ != AUTH_IDLE && authPhase_ != AUTH_DONE) { authStep(now); return; }   // waehrend der Anmeldung nicht abfragen
  // Schweigt das BMS auf mehrere Abfragen, ist es vermutlich gesperrt: wie die JBD-App den Schluessel senden
  if (authPhase_ == AUTH_IDLE && !status.online && unanswered_ >= 3 && client_->isConnected()) { startAuth(); return; }
  if (now - lastPollAt_ >= config::bms::POLL_MS) {
    // Schreibart nach den Eigenschaften der Kennlinie; schweigt das BMS, abwechseln.
    const bool mitAntwort = jbdWriteWithResponse(command_->canWriteNoResponse(), command_->canWrite(), unanswered_);
    if (request(requestCellsNext_ ? 0x04 : 0x03, mitAntwort)) {
      ++writeOks_;
    } else {
      ++writeFails_;
      // Ein BMS mit Passwort oder Kopplungszwang lehnt das Schreiben ab: einmal eine verschluesselte Verbindung versuchen.
      if (!securityTried_ && writeFails_ >= 2 && writeOks_ == 0) {
        securityTried_ = true;
        Serial.println("JBD: Schreiben abgelehnt, versuche Kopplung");
        client_->secureConnection();
      }
    }
    if (unanswered_ < 250) ++unanswered_;
    requestCellsNext_ = !requestCellsNext_;
    lastPollAt_ = now;
  }
  if (status.updatedAt && status.ageMs() > config::bms::OFFLINE_MS) status.fail("BMS data timeout", BMS_DIAG_NO_ANSWER);
  refineDiag();
  if (!probed_ && client_ && client_->isConnected() && !status.online && unanswered_ >= 4) runProbe();
}

void JbdBms::setPassword(const char* password) {
  portENTER_CRITICAL(&mux_);
  if (jbdauth::validPassword(password)) memcpy(password_, password, jbdauth::PASSWORD_LEN + 1);
  else memcpy(password_, "123123", jbdauth::PASSWORD_LEN + 1);
  portEXIT_CRITICAL(&mux_);
  authRetryReq_ = true;
}

bool JbdBms::sendAuth(const uint8_t* frame, size_t length) {
  if (!command_) return false;
  // wie die JBD-App: ohne Bestaetigung, wenn die Kennlinie das kann
  return command_->writeValue(frame, length, !command_->canWriteNoResponse());
}

void JbdBms::startAuth() {
  if (!command_) return;
  uint8_t frame[jbdauth::MAX_FRAME];
  const size_t n = jbdauth::appKey(frame);
  authPhase_ = AUTH_APPKEY; authResult_ = AUTHRES_NONE;
  ++authAttempts_; authTrailLen_ = 0; authTrail_[0] = '\0';
  portENTER_CRITICAL(&mux_); authRxNew_ = false; portEXIT_CRITICAL(&mux_);
  authSentAt_ = millis();
  Serial.printf("JBD: keine Antwort auf die Abfrage, melde mich wie die JBD-App an (Versuch %u)\n", (unsigned)authAttempts_);
  sendAuth(frame, n);
}

void JbdBms::finishAuth(AuthResult result) {
  authResult_ = result; authPhase_ = AUTH_DONE;
  Serial.printf("JBD-Anmeldung (Versuch %u): %s  [%s]\n", (unsigned)authAttempts_, authText(), authTrail_);
  const bool frei = result == AUTHRES_NO_PASSWORD || result == AUTHRES_OK;
  if (frei) {
    unanswered_ = 0; lastPollAt_ = 0;   // sofort abfragen
  } else if (authAttempts_ < 2) {
    authRetryAt_ = millis() + 4000;     // einmal wiederholen, bevor ein Fehler gemeldet wird
  } else if (result != AUTHRES_NO_REPLY) {
    portENTER_CRITICAL(&mux_); status.diag = BMS_DIAG_PASSWORD_WRONG; portEXIT_CRITICAL(&mux_);
  }
  // Kurzbericht zur Anmeldung, auch wenn sie gelang: so laesst sich der Ablauf am Display nachlesen.
  reportLen_ = 0; report_[0] = '\0';
  addReport("BMS %s\nAnmeldung (Versuch %u): %s\n%s\n", targetAddress_.c_str(), (unsigned)authAttempts_, authText(), authTrail_);
  reportNew_ = true;
}

const char* JbdBms::authText() const {
  switch (authResult_) {
    case AUTHRES_NO_PASSWORD:      return "kein Passwort noetig";
    case AUTHRES_OK:               return "Passwort angenommen";
    case AUTHRES_KEY_REFUSED:      return "Schluessel abgelehnt";
    case AUTHRES_PASSWORD_REFUSED: return "Passwort abgelehnt";
    case AUTHRES_ROOT_REFUSED:     return "zweite Stufe abgelehnt";
    case AUTHRES_NO_REPLY:         return "keine Antwort";
    default:                       return "nicht versucht";
  }
}

// Ein Schritt der Anmeldung: Antwort aus dem Postfach holen, den naechsten Rahmen senden, nach 3 s Stille aufgeben.
void JbdBms::authStep(uint32_t now) {
  jbdauth::Reply antwort;
  bool habe = false;
  portENTER_CRITICAL(&mux_);
  if (authRxNew_) { antwort = authRx_; authRxNew_ = false; habe = true; }
  portEXIT_CRITICAL(&mux_);
  if (!habe) {
    if (now - authSentAt_ > 3000) finishAuth(AUTHRES_NO_REPLY);   // aelteres BMS ohne Anmeldung: normal weiterfragen
    return;
  }
  const uint8_t v = antwort.length ? antwort.data[0] : 0xFF;
  if (authTrailLen_ + 7 < sizeof(authTrail_))
    authTrailLen_ += snprintf(authTrail_ + authTrailLen_, sizeof(authTrail_) - authTrailLen_, "%02X:%02X ", (unsigned)antwort.command, (unsigned)v);
  uint8_t frame[jbdauth::MAX_FRAME];
  uint8_t mac[6];
  const bool macOk = jbdauth::parseMac(targetAddress_.c_str(), mac);
  size_t n = 0;
  switch (authPhase_) {
    case AUTH_APPKEY:
      if (antwort.command != jbdauth::CMD_APP_KEY) return;
      if (v == 0x02) { finishAuth(AUTHRES_NO_PASSWORD); return; }
      if (v != 0x00) { finishAuth(AUTHRES_KEY_REFUSED); return; }
      n = jbdauth::randomRequest(frame); authPhase_ = AUTH_RANDOM1; break;
    case AUTH_RANDOM1:
      if (antwort.command != jbdauth::CMD_RANDOM) return;
      authRandom_ = v;
      if (!macOk) { finishAuth(AUTHRES_NO_REPLY); return; }
      portENTER_CRITICAL(&mux_);
      n = jbdauth::userPassword(mac, password_, authRandom_, frame);
      portEXIT_CRITICAL(&mux_);
      authPhase_ = AUTH_USERPW; break;
    case AUTH_USERPW:
      if (antwort.command != jbdauth::CMD_USER_PW) return;
      if (v != 0x00) { finishAuth(AUTHRES_PASSWORD_REFUSED); return; }
      n = jbdauth::randomRequest(frame); authPhase_ = AUTH_RANDOM2; break;
    case AUTH_RANDOM2:
      if (antwort.command != jbdauth::CMD_RANDOM) return;
      authRandom_ = v;
      if (!macOk) { finishAuth(AUTHRES_NO_REPLY); return; }
      n = jbdauth::rootPassword(mac, authRandom_, frame);
      authPhase_ = AUTH_ROOTPW; break;
    case AUTH_ROOTPW:
      if (antwort.command != jbdauth::CMD_ROOT_PW) return;
      finishAuth(v == 0x00 ? AUTHRES_OK : AUTHRES_ROOT_REFUSED);
      return;
    default: return;
  }
  authSentAt_ = now;
  sendAuth(frame, n);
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
  {   // Antwort auf die Anmeldung (FF AA ...): ins Postfach, nicht als Datenrahmen behandeln
    jbdauth::Reply antwort;
    if (jbdauth::parse(bytes, length, antwort)) {
      portENTER_CRITICAL(&mux_); authRx_ = antwort; authRxNew_ = true; portEXIT_CRITICAL(&mux_);
      Serial.printf("JBD Anmeldeantwort 0x%02X: %02X\n", (unsigned)antwort.command, antwort.length ? (unsigned)antwort.data[0] : 0xFFu);
      return;
    }
  }
  ++rawNotifies_;
  if (firstRawLen_ == 0 && length > 0) { firstRawLen_ = length < sizeof(firstRaw_) ? length : sizeof(firstRaw_); memcpy(firstRaw_, bytes, firstRawLen_); }
  if (rawNotifies_ <= 6) {   // die ersten Antworten roh ins Protokoll (USB), zur Fehlersuche
    char hex[40] = ""; const size_t n = length < 12 ? length : 12;
    for (size_t i = 0; i < n; ++i) snprintf(hex + i * 3, 4, "%02X ", bytes[i]);
    Serial.printf("JBD Benachrichtigung %lu: %u Byte: %s\n", (unsigned long)rawNotifies_, (unsigned)length, hex);
  }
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
  if (frame[2] != 0 || (actual != fullCheck && actual != payloadCheck)) { status.fail("invalid JBD frame", BMS_DIAG_BAD_FRAME); return; }
  unanswered_ = 0;   // gueltige Antwort: die gewaehlte Schreibart funktioniert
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


// ---- Bericht fuer die Fehlersuche ------------------------------------------------------------
namespace {
// 16-Bit-Kennungen kurz ("ff01"), alles andere mit den ersten 8 Zeichen.
void shortUuid(const NimBLEUUID& u, char* out) {
  NimBLEUUID w = u;
  const std::string s = w.to128().toString();
  if (s.size() >= 36 && s.compare(0, 4, "0000") == 0 && s.compare(8, 28, "-0000-1000-8000-00805f9b34fb") == 0) {
    memcpy(out, s.c_str() + 4, 4); out[4] = '\0';
  } else {
    strncpy(out, s.c_str(), 8); out[8] = '\0';
  }
}
}  // namespace

void JbdBms::addReport(const char* fmt, ...) {
  if (reportLen_ >= sizeof(report_) - 1) return;
  va_list ap; va_start(ap, fmt);
  const int n = vsnprintf(report_ + reportLen_, sizeof(report_) - reportLen_, fmt, ap);
  va_end(ap);
  if (n > 0) reportLen_ = (reportLen_ + n < sizeof(report_) - 1) ? reportLen_ + n : sizeof(report_) - 1;
}

void JbdBms::probeNotify(NimBLERemoteCharacteristic* c, uint8_t* data, size_t length, bool) {
  JbdBms* self = activeInstance;
  if (!self || self->probeRxN_ >= 6 || !c) return;
  ProbeRx& r = self->probeRx_[self->probeRxN_];
  shortUuid(c->getUUID(), r.uuid);
  r.len = length > 255 ? 255 : length;
  memcpy(r.b, data, length < sizeof(r.b) ? length : sizeof(r.b));
  self->probeRxN_ = self->probeRxN_ + 1;
}

bool JbdBms::takeReport(char* out, size_t cap, size_t& len) {
  if (!reportNew_ || cap == 0) return false;
  reportNew_ = false;
  len = reportLen_ < cap ? reportLen_ : cap;
  memcpy(out, report_, len);
  return true;
}

// Das BMS ist verbunden, antwortet aber nicht: listet alle Dienste und Kennlinien samt lesbarer Werte auf und schickt
// auf jede beschreibbare Kennlinie die Abfrage der passenden BMS-Familie (JBD, Daly, JK), um zu sehen, was es spricht.
// Laeuft hoechstens einmal je Verbindung und blockiert den Hauptablauf einige Sekunden.
void JbdBms::runProbe() {
  probed_ = true;
  reportLen_ = 0; report_[0] = '\0';
  addReport("BMS %s\nJBD-Abfragen: %lu ok, %lu abgelehnt, %lu Antworten", targetAddress_.c_str(),
            (unsigned long)writeOks_, (unsigned long)writeFails_, (unsigned long)rawNotifies_);
  if (firstRawLen_) {
    addReport(", erste:");
    for (uint8_t i = 0; i < firstRawLen_; ++i) addReport(" %02x", firstRaw_[i]);
  }
  addReport("\nAnmeldung: %s %s\n", authText(), authTrail_);
  struct Writer { NimBLERemoteCharacteristic* ch; char svc[9]; char chr[9]; };
  Writer writers[3];
  size_t writerCount = 0;
  NimBLERemoteCharacteristic* subs[4] = {nullptr, nullptr, nullptr, nullptr};
  size_t subCount = 0;
  // Bereits gefundene Dienste weiterverwenden (false): getServices(true) loescht sie samt Kennlinien, und command_/notify_
  // zeigten danach ins Leere.
  std::vector<NimBLERemoteService*>* services = client_->getServices(false);
  if (services && services->empty()) services = client_->getServices(true);   // nichts gespeichert: gibt es noch keine Zeiger
  if (services) {
    for (NimBLERemoteService* s : *services) {
      char su[9]; shortUuid(s->getUUID(), su);
      if (!strcasecmp(su, "1801")) continue;
      addReport("%s:", su);
      std::vector<NimBLERemoteCharacteristic*>* chars = s->getCharacteristics(false);
      if (chars) {
        for (NimBLERemoteCharacteristic* c : *chars) {
          char cu[9]; shortUuid(c->getUUID(), cu);
          addReport(" %s[%s%s%s%s%s]", cu, c->canRead() ? "R" : "", c->canWrite() ? "W" : "",
                    c->canWriteNoResponse() ? "w" : "", c->canNotify() ? "N" : "", c->canIndicate() ? "I" : "");
          if (c->canRead()) {   // lesbare Werte: Hersteller-Kennung (2a50) und Startwerte verraten das BMS-Modell
            const std::string v = c->readValue();
            const size_t n = v.size() < 8 ? v.size() : 8;
            if (n) { addReport("="); for (size_t k = 0; k < n; ++k) addReport("%02x", (unsigned)(uint8_t)v[k]); }
          }
          if ((c->canWrite() || c->canWriteNoResponse()) && c != command_ && writerCount < 3) {
            writers[writerCount].ch = c;
            strcpy(writers[writerCount].svc, su); strcpy(writers[writerCount].chr, cu);
            ++writerCount;
          }
          if ((c->canNotify() || c->canIndicate()) && c != notify_ && subCount < 4) subs[subCount++] = c;
        }
      }
      addReport("\n");
    }
  } else {
    addReport("Dienste nicht lesbar\n");
  }
  for (size_t i = 0; i < subCount; ++i) subs[i]->subscribe(subs[i]->canNotify(), probeNotify, false);
  probeRxN_ = 0;
  auto sende = [&](const Writer& w, const char* name, const uint8_t* frame, size_t len) {
    const uint8_t vorher = probeRxN_;
    w.ch->writeValue(frame, len, w.ch->canWrite());
    delay(1500);
    if (probeRxN_ == vorher) { addReport("%s %s: keine Antwort\n", w.chr, name); return; }
    for (uint8_t i = vorher; i < probeRxN_ && i < 6; ++i) {
      addReport("%s %s: %s %uB", w.chr, name, probeRx_[i].uuid, (unsigned)probeRx_[i].len);
      const uint8_t n = probeRx_[i].len < sizeof(probeRx_[i].b) ? probeRx_[i].len : sizeof(probeRx_[i].b);
      for (uint8_t k = 0; k < n; ++k) addReport(" %02x", probeRx_[i].b[k]);
      addReport("\n");
    }
  };
  static const uint8_t jbd[7] = {0xDD, 0xA5, 0x03, 0x00, 0xFF, 0xFD, 0x77};
  static const uint8_t daly[13] = {0xA5, 0x40, 0x90, 0x08, 0, 0, 0, 0, 0, 0, 0, 0, 0x7D};   // Spannung, Strom, Ladezustand
  static const uint8_t jkInfo[20] = {0xAA, 0x55, 0x90, 0xEB, 0x97, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x11};
  static const uint8_t jkZellen[20] = {0xAA, 0x55, 0x90, 0xEB, 0x96, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10};
  for (size_t i = 0; i < writerCount; ++i) {
    const Writer& w = writers[i];
    if (!strcasecmp(w.svc, "fff0")) sende(w, "Daly", daly, sizeof(daly));
    else if (!strcasecmp(w.svc, "ffe0")) { sende(w, "JK", jkInfo, sizeof(jkInfo)); sende(w, "JK2", jkZellen, sizeof(jkZellen)); }
    else sende(w, "JBD", jbd, sizeof(jbd));
  }
  if (!writerCount) addReport("Keine weitere beschreibbare Kennlinie.\n");
  for (size_t i = 0; i < subCount; ++i) subs[i]->unsubscribe();
  Serial.printf("BMS-Bericht (%u Zeichen):\n%s\n", (unsigned)reportLen_, report_);
  reportNew_ = true;
}
