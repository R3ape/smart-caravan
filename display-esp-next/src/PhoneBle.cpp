// BLE-Zugang fuer die Handy-App: GATT-Dienst, Kopplung, Tunnel zum eigenen Webserver.
// Aufbau und Telegramme: docs/HANDY-PROTOKOLL.md. Die reine Logik (Rahmen, Kopplungsfenster,
// Schluesselliste) steht in PhoneProto.h und wird am Rechner getestet.
#include "PhoneBle.h"

#include <ArduinoJson.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_random.h>

#include "PhoneProto.h"
#include "SysLog.h"
#include "Version.h"

extern WebServer server;   // main.cpp

namespace phoneble {
namespace {

using namespace phoneproto;

constexpr const char* kSvcUuid  = "5ca7ab20-0001-4b00-8b00-000000000001";
constexpr const char* kReqUuid  = "5ca7ab20-0002-4b00-8b00-000000000001";   // App -> Display (Schreiben)
constexpr const char* kRespUuid = "5ca7ab20-0003-4b00-8b00-000000000001";   // Display -> App (Benachrichtigung)
constexpr const char* kInfoUuid = "5ca7ab20-0004-4b00-8b00-000000000001";   // Lesen: Kennung des Displays
constexpr const char* kWarnUuid = "5ca7ab20-0005-4b00-8b00-000000000001";   // Warnmeldung (Lesen, Notify)
constexpr int kMaxConn = 2;
constexpr uint32_t kLoopbackMs = 4000;

struct Conn {
  uint16_t handle = 0xFFFF;
  Assembler in;
  uint16_t mtu = 23;
  bool authed = false;
  bool hasKey = false;
  uint8_t key[kKeyBytes] = {};
  uint8_t fails = 0;
  bool warnAbo = false;    // Warnmeldung abonniert
  bool warnOffen = false;  // Meldung steht noch aus
};

Conn g_conn[kMaxConn];
NimBLECharacteristic* g_resp = nullptr;
NimBLECharacteristic* g_info = nullptr;
NimBLECharacteristic* g_warn = nullptr;
WarnStand g_warnStand;

// Warum wurde zuletzt getrennt? Der Rueckruf merkt es sich, loop() schreibt es ins Protokoll.
volatile int g_trennGrund = 0;
volatile bool g_getrennt = false;

constexpr uint32_t kPruefMs = 3000;          // Takt der Selbstpruefung
constexpr uint32_t kAuffrischMs = 60000;    // ohne Handy jede Minute die Aussendung neu setzen

Conn* freierPlatz() {
  for (auto& c : g_conn) if (c.handle == 0xFFFF) return &c;
  return nullptr;
}

PairingGate g_gate;
PhoneKeys g_keys;
Preferences g_prefs;
char g_secret[33] = {};      // Laufzeitschluessel: nur das Display kennt ihn, er kommt nie ueber Funk

// Eine Anfrage wartet auf die Bearbeitung in loop().
struct Pending {
  volatile bool used = false;
  uint16_t handle = 0;
  uint8_t id = 0;
  size_t len = 0;
  uint8_t data[kMaxRequest + 1];
} g_pending;

Conn* findConn(uint16_t handle) {
  for (auto& c : g_conn) if (c.handle == handle) return &c;
  return nullptr;
}

void keysLoad() {
  uint8_t blob[PhoneKeys::kBlob] = {};
  g_prefs.getBytes("keys", blob, sizeof(blob));
  g_keys.fromBlob(blob);
}
void keysSave() {
  uint8_t blob[PhoneKeys::kBlob];
  g_keys.toBlob(blob);
  g_prefs.putBytes("keys", blob, sizeof(blob));
}

void infoUpdate() {
  if (!g_info) return;
  char buf[96];
  snprintf(buf, sizeof(buf), "{\"proto\":%u,\"fw\":\"%s\",\"pairing\":%s,\"phones\":%d}",
           (unsigned)kProtoVersion, FIRMWARE_VERSION, g_gate.isOpen(millis()) ? "true" : "false", g_keys.count());
  g_info->setValue(reinterpret_cast<const uint8_t*>(buf), strlen(buf));
}

// ---- Antwort senden ----------------------------------------------------------------------
void sendResponse(Conn& c, uint8_t id, uint16_t status, const uint8_t* body, size_t bodyLen) {
  if (!g_resp || c.handle == 0xFFFF) return;
  const uint16_t handle = c.handle;
  ResponseChunker chunk(id, status, body, bodyLen, frameData(c.mtu));
  uint8_t frame[260];
  while (!chunk.done()) {
    const size_t n = chunk.next(frame);
    if (!n) return;
    bool ok = false;
    for (int versuch = 0; versuch < 60 && !ok; ++versuch) {   // der Funkpuffer kann kurz voll sein
      if (c.handle != handle) return;                          // Handy inzwischen weg
      ok = g_resp->notify(frame, n, handle);
      if (!ok) delay(8);
    }
    if (!ok) { sysLog(LogLevel::Warn, "PHONE", "Antwort abgebrochen (Funkpuffer)"); return; }
  }
}
void sendJson(Conn& c, uint8_t id, uint16_t status, const char* json) {
  sendResponse(c, id, status, reinterpret_cast<const uint8_t*>(json), strlen(json));
}

// ---- Weiterreichen an den Webserver ------------------------------------------------------
uint8_t* allocBig(size_t n) {
  uint8_t* p = static_cast<uint8_t*>(heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!p) p = static_cast<uint8_t*>(malloc(n));
  return p;
}

// Schickt die Anfrage an 127.0.0.1:80 und bedient den Webserver dabei selbst (wir sind im
// selben Task wie handleClient, ein blockierendes Warten haette sonst nie Antwort).
void forward(Conn& c, uint8_t id, const Request& r) {
  WiFiClient cl;
  if (!cl.connect(IPAddress(127, 0, 0, 1), 80, 1000)) { sendJson(c, id, 502, "{\"error\":\"Webserver nicht erreichbar\"}"); return; }
  String head;
  head.reserve(320);
  head += r.method; head += ' '; head += r.path;
  if (r.queryLen) { head += '?'; head.concat(r.query, r.queryLen); }
  head += " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\nX-Phone: ";
  head += g_secret;
  head += c.authed ? "\r\nX-Phone-Auth: 1" : "\r\nX-Phone-Auth: 0";
  if (r.bodyLen) { head += "\r\nContent-Type: application/json\r\nContent-Length: "; head += String((unsigned)r.bodyLen); }
  head += "\r\n\r\n";
  cl.write(reinterpret_cast<const uint8_t*>(head.c_str()), head.length());
  if (r.bodyLen) cl.write(reinterpret_cast<const uint8_t*>(r.body), r.bodyLen);

  constexpr size_t kCap = kMaxResponse + 1024;   // Kopfzeilen + Rumpf
  uint8_t* buf = allocBig(kCap + 1);
  if (!buf) { cl.stop(); sendJson(c, id, 500, "{\"error\":\"Speicher\"}"); return; }
  size_t got = 0;
  bool tooBig = false;
  const uint32_t t0 = millis();
  while (millis() - t0 < kLoopbackMs) {
    server.handleClient();
    while (cl.available()) {
      const int b = cl.read();
      if (b < 0) break;
      if (got < kCap) buf[got++] = static_cast<uint8_t>(b); else tooBig = true;
    }
    if (!cl.connected() && !cl.available()) break;
    delay(1);
  }
  cl.stop();
  buf[got] = 0;

  // Statuszeile "HTTP/1.1 200 OK", dann Kopfzeilen bis zur Leerzeile
  uint16_t status = 502;
  const char* text = reinterpret_cast<const char*>(buf);
  const char* sp = got > 12 ? strchr(text, ' ') : nullptr;
  if (sp) status = static_cast<uint16_t>(atoi(sp + 1));
  const char* sep = strstr(text, "\r\n\r\n");
  if (!sep || !status) { free(buf); sendJson(c, id, 502, "{\"error\":\"Antwort des Webservers unlesbar\"}"); return; }
  const char* chunked = strcasestr(text, "Transfer-Encoding: chunked");
  if (chunked && chunked < sep) { free(buf); sendJson(c, id, 502, "{\"error\":\"Antwort nicht darstellbar\"}"); return; }
  const uint8_t* body = reinterpret_cast<const uint8_t*>(sep + 4);
  const size_t bodyLen = got - static_cast<size_t>(body - buf);
  if (tooBig || bodyLen > kMaxResponse) { free(buf); sendJson(c, id, 413, "{\"error\":\"Antwort zu gross fuer Bluetooth\"}"); return; }
  sendResponse(c, id, status, body, bodyLen);
  free(buf);
}

// ---- Eigene Anfragen /ble/... ------------------------------------------------------------
void handleOwn(Conn& c, uint8_t id, const Request& r) {
  const bool post = !strcmp(r.method, "POST");
  if (!strcmp(r.path, "/ble/info") && !strcmp(r.method, "GET")) {
    char buf[160];
    snprintf(buf, sizeof(buf), "{\"proto\":%u,\"fw\":\"%s\",\"pairing\":%s,\"phones\":%d,\"authed\":%s}",
             (unsigned)kProtoVersion, FIRMWARE_VERSION, g_gate.isOpen(millis()) ? "true" : "false",
             g_keys.count(), c.authed ? "true" : "false");
    sendJson(c, id, 200, buf);
    return;
  }
  if (!strcmp(r.path, "/ble/pair") && post) {
    StaticJsonDocument<96> doc;
    if (deserializeJson(doc, r.body, r.bodyLen) || !doc["code"].is<const char*>()) { sendJson(c, id, 400, "{\"error\":\"code fehlt\"}"); return; }
    switch (g_gate.tryCode(millis(), doc["code"].as<const char*>())) {
      case PairingGate::Ok: {
        uint8_t key[kKeyBytes];
        esp_fill_random(key, sizeof(key));
        g_keys.add(key);
        keysSave();
        memcpy(c.key, key, sizeof(key)); c.hasKey = true; c.authed = true;
        char hex[kKeyBytes * 2 + 1], out[80];
        keyToHex(key, hex);
        snprintf(out, sizeof(out), "{\"ok\":true,\"key\":\"%s\"}", hex);
        sendJson(c, id, 200, out);
        sysLog(LogLevel::Info, "PHONE", "Handy gekoppelt (%d gespeichert)", g_keys.count());
        infoUpdate();
        return;
      }
      case PairingGate::Wrong:  sendJson(c, id, 403, "{\"error\":\"Code falsch\"}"); return;
      case PairingGate::Locked: sendJson(c, id, 429, "{\"error\":\"Zu viele Fehlversuche, Kopplung am Display neu starten\"}"); infoUpdate(); return;
      default:                  sendJson(c, id, 409, "{\"error\":\"Kopplung am Display nicht geoeffnet\"}"); return;
    }
  }
  if (!strcmp(r.path, "/ble/auth") && post) {
    StaticJsonDocument<96> doc;
    uint8_t key[kKeyBytes];
    const bool lesbar = !deserializeJson(doc, r.body, r.bodyLen) && doc["key"].is<const char*>() &&
                        keyFromHex(doc["key"].as<const char*>(), key);
    if (lesbar && g_keys.check(key)) {
      memcpy(c.key, key, sizeof(key)); c.hasKey = true; c.authed = true; c.fails = 0;
      sendJson(c, id, 200, "{\"ok\":true}");
      return;
    }
    if (++c.fails >= 5) {   // wer fuenfmal falsch raet, wird getrennt
      sendJson(c, id, 401, "{\"error\":\"Schluessel ungueltig\"}");
      if (auto* srv = NimBLEDevice::getServer()) srv->disconnect(c.handle);
      return;
    }
    sendJson(c, id, 401, "{\"error\":\"Schluessel ungueltig\"}");
    return;
  }
  if (!strcmp(r.path, "/ble/unpair") && post) {   // nur das eigene Handy
    if (!c.authed || !c.hasKey) { sendJson(c, id, 401, "{\"error\":\"Anmeldung erforderlich\"}"); return; }
    g_keys.remove(c.key); keysSave();
    c.authed = false; c.hasKey = false; memset(c.key, 0, sizeof(c.key));
    sendJson(c, id, 200, "{\"ok\":true}");
    infoUpdate();
    return;
  }
  sendJson(c, id, 404, "{\"error\":\"unbekannt\"}");
}

bool openWithoutLogin(const Request& r) {
  return !strcmp(r.method, "GET") && (!strcmp(r.path, "/api/telemetry") || !strcmp(r.path, "/api/status"));
}

void handleRequest(Conn& c, uint8_t id, const uint8_t* msg, size_t len) {
  Request r;
  if (!parseRequest(msg, len, r)) { sendJson(c, id, 400, "{\"error\":\"Anfrage unlesbar\"}"); return; }
  if (!strncmp(r.path, "/ble/", 5)) { handleOwn(c, id, r); return; }
  if (strncmp(r.path, "/api/", 5) != 0) { sendJson(c, id, 404, "{\"error\":\"nur /api/ ueber Bluetooth\"}"); return; }
  if (!c.authed && !openWithoutLogin(r)) { sendJson(c, id, 401, "{\"error\":\"Anmeldung erforderlich\"}"); return; }
  if (!strcmp(r.path, "/api/ota/upload") || !strcmp(r.path, "/api/history.csv")) {
    sendJson(c, id, 501, "{\"error\":\"Nur ueber das Caravan-WLAN moeglich\"}");
    return;
  }
  forward(c, id, r);
}

// Die Aussendung jedes Mal vollstaendig neu setzen. Am Geraet gesehen: das Display sendete, aber
// ohne Service-Kennung, und nach genau der sucht die App. Der Name gehoert in die Scan-Antwort,
// er passt nicht neben die 128-Bit-Kennung.
bool sichtbarStarten() {
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->stop();
  NimBLEAdvertisementData daten, antwort;
  daten.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  daten.addServiceUUID(kSvcUuid);
  antwort.setName("CaravanDisplay");
  adv->enableScanResponse(true);
  const bool gesetzt = adv->setAdvertisementData(daten) && adv->setScanResponseData(antwort);
  return adv->start() && gesetzt;
}

// ---- GATT-Rueckrufe (laufen im Bluetooth-Task) --------------------------------------------
class ServerCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* srv, NimBLEConnInfo& info) override {
    Conn* frei = freierPlatz();
    if (!frei) { srv->disconnect(info.getConnHandle()); return; }   // beide Plaetze belegt
    *frei = Conn();
    frei->handle = info.getConnHandle();
    frei->mtu = info.getMTU();
    // Beim Verbinden endet die Sichtbarkeit: fuer das zweite Handy neu starten.
    if (freierPlatz()) sichtbarStarten();
  }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo& info, int grund) override {
    g_trennGrund = grund; g_getrennt = true;
    if (Conn* c = findConn(info.getConnHandle())) { c->handle = 0xFFFF; c->authed = false; c->in.reset(); }
    sichtbarStarten();
  }
  void onMTUChange(uint16_t mtu, NimBLEConnInfo& info) override {
    if (Conn* c = findConn(info.getConnHandle())) c->mtu = mtu;
  }
};

class ReqCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* chr, NimBLEConnInfo& info) override {
    Conn* c = findConn(info.getConnHandle());
    if (!c) return;
    const NimBLEAttValue& v = chr->getValue();
    switch (c->in.feed(v.data(), v.size(), millis())) {
      case Assembler::Complete:
        if (g_pending.used) { sendJson(*c, c->in.id(), 429, "{\"error\":\"beschaeftigt\"}"); break; }
        memcpy(g_pending.data, c->in.data(), c->in.size());
        g_pending.len = c->in.size();
        g_pending.id = c->in.id();
        g_pending.handle = c->handle;
        g_pending.used = true;   // zuletzt setzen: erst jetzt darf loop() lesen
        break;
      case Assembler::TooBig:
        sendJson(*c, c->in.id(), 413, "{\"error\":\"Anfrage zu gross\"}");
        break;
      default: break;
    }
  }
};

class WarnCb : public NimBLECharacteristicCallbacks {
  void onSubscribe(NimBLECharacteristic*, NimBLEConnInfo& info, uint16_t wert) override {
    if (Conn* c = findConn(info.getConnHandle())) c->warnAbo = (wert & 1) != 0;
  }
  void onRead(NimBLECharacteristic* chr, NimBLEConnInfo& info) override {
    Conn* c = findConn(info.getConnHandle());
    uint8_t paket[kWarnBytes];
    g_warnStand.paket(paket);
    chr->setValue(paket, c && c->authed ? sizeof(paket) : 0);   // ohne Anmeldung nichts
  }
};

// Selbstheilung: Nach Abbruechen ausser Reichweite war das Display bis zum Neustart nicht mehr findbar.
// Tote Plaetze freigeben und die Sichtbarkeit wieder einschalten, mit Protokoll.
void selbstpruefung() {
  static uint32_t letzte = 0, frisch = 0;
  static bool startFehler = false;
  if (g_getrennt) {
    g_getrennt = false;
    sysLog(LogLevel::Info, "PHONE", "Getrennt, Grund %d, noch verbunden %d, Heap %u",
           g_trennGrund, connectedCount(), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
  }
  const uint32_t jetzt = millis();
  if (jetzt - letzte < kPruefMs) return;
  letzte = jetzt;

  for (auto& c : g_conn) {
    if (c.handle == 0xFFFF) continue;
    ble_gap_conn_desc desc;
    if (ble_gap_conn_find(c.handle, &desc) == 0) continue;   // Verbindung gibt es wirklich
    sysLog(LogLevel::Warn, "PHONE", "Tote Verbindung %u aufgeraeumt", (unsigned)c.handle);
    c.handle = 0xFFFF; c.authed = false; c.in.reset();
  }

  if (!freierPlatz()) return;
  // Ohne Handy regelmaessig auffrischen, auch wenn angeblich gesendet wird.
  const bool auffrischen = connectedCount() == 0 && jetzt - frisch >= kAuffrischMs;
  if (!auffrischen && NimBLEDevice::getAdvertising()->isAdvertising()) { startFehler = false; return; }
  frisch = jetzt;
  const bool ok = sichtbarStarten();
  if (!ok && !startFehler)
    sysLog(LogLevel::Warn, "PHONE", "Sichtbarkeit laesst sich nicht starten, Heap %u",
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
  startFehler = !ok;
}

ServerCb g_serverCb;
ReqCb g_reqCb;
WarnCb g_warnCb;

}  // namespace

void begin() {
  uint8_t raw[16];
  esp_fill_random(raw, sizeof(raw));
  keyToHex(raw, g_secret);
  g_prefs.begin("phone", false);
  keysLoad();

  NimBLEServer* srv = NimBLEDevice::createServer();
  srv->setCallbacks(&g_serverCb, false);
  srv->advertiseOnDisconnect(true);
  NimBLEService* svc = srv->createService(kSvcUuid);
  // Schreiben und Lesen nur auf verschluesselter Verbindung: das Handy koppelt sich beim ersten
  // Zugriff (Just Works mit Bonding), danach laeuft alles verschluesselt.
  NimBLECharacteristic* req = svc->createCharacteristic(
      kReqUuid, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_ENC, kMaxRequest);
  req->setCallbacks(&g_reqCb);
  g_resp = svc->createCharacteristic(kRespUuid, NIMBLE_PROPERTY::NOTIFY | NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC, 260);
  g_info = svc->createCharacteristic(kInfoUuid, NIMBLE_PROPERTY::READ, 96);
  infoUpdate();
  // Zuletzt angelegt, damit die Kennungen der bisherigen Merkmale gleich bleiben.
  g_warn = svc->createCharacteristic(kWarnUuid, NIMBLE_PROPERTY::NOTIFY | NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC, kWarnBytes);
  g_warn->setCallbacks(&g_warnCb);
  srv->start();

  sichtbarStarten();
  sysLog(LogLevel::Info, "PHONE", "Handy-BLE bereit (%d Handys gekoppelt)", g_keys.count());
}

void pump() {
  selbstpruefung();
  if (!g_pending.used) return;
  Conn* c = findConn(g_pending.handle);
  if (c) handleRequest(*c, g_pending.id, g_pending.data, g_pending.len);
  g_pending.used = false;
}

void warnStand(uint32_t listId, uint32_t signatur, uint8_t hoechsteStufe) {
  static const uint32_t startWert = esp_random();
  const bool neu = g_warnStand.setze(listId, signatur, hoechsteStufe, startWert);
  if (!g_warn) return;
  for (auto& c : g_conn) {
    if (neu) c.warnOffen = true;
    if (!c.warnOffen || c.handle == 0xFFFF || !c.authed || !c.warnAbo) continue;
    uint8_t paket[kWarnBytes];
    g_warnStand.paket(paket);
    if (g_warn->notify(paket, sizeof(paket), c.handle)) c.warnOffen = false;   // sonst naechste Runde
  }
}

bool isInternal(WebServer& srv) {
  if (srv.client().remoteIP() != IPAddress(127, 0, 0, 1)) return false;
  const String h = srv.header("X-Phone");
  if (h.length() != 32) return false;
  uint8_t diff = 0;                                  // Vergleich in konstanter Zeit
  for (int i = 0; i < 32; ++i) diff |= static_cast<uint8_t>(h[i] ^ g_secret[i]);
  return diff == 0;
}
bool isInternalAuthed(WebServer& srv) { return isInternal(srv) && srv.header("X-Phone-Auth") == "1"; }

void openPairing() {
  g_gate.open(millis(), esp_random() % 1000000);
  infoUpdate();
}
void closePairing() { g_gate.close(); infoUpdate(); }
bool pairingOpen() { return g_gate.isOpen(millis()); }
uint32_t pairingCode() { return g_gate.code(); }
uint32_t pairingSecondsLeft() { return g_gate.secondsLeft(millis()); }
int phoneCount() { return g_keys.count(); }
int connectedCount() { int n = 0; for (auto& c : g_conn) if (c.handle != 0xFFFF) ++n; return n; }
bool visible() { return NimBLEDevice::getAdvertising()->isAdvertising(); }
void forgetAll() {
  g_keys.clear();
  keysSave();
  for (auto& c : g_conn) {
    c.authed = false; c.hasKey = false;
    if (c.handle != 0xFFFF) if (auto* srv = NimBLEDevice::getServer()) srv->disconnect(c.handle);
  }
  infoUpdate();
  sysLog(LogLevel::Info, "PHONE", "Alle Handys entfernt");
}

}  // namespace phoneble
