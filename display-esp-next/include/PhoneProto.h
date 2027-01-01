#pragma once
// Handy-Protokoll ueber BLE (Version 1): Telegramme, Zerlegung in Rahmen, Kopplung.
// Reine C++-Logik ohne Funk und Flash, damit sie am Rechner getestet werden kann
// (tests/host/test_phoneproto.cpp). Beschrieben ist alles in docs/HANDY-PROTOKOLL.md.
//
// Ein Telegramm (Anfrage oder Antwort) wird in Rahmen geschnitten, die je in ein BLE-Paket passen:
//   Byte 0   Merker: 0x80 = erster Rahmen, 0x40 = letzter Rahmen (ein einzelner Rahmen: 0xC0)
//   Byte 1   Kennung der Anfrage (die App waehlt sie, die Antwort uebernimmt sie)
//   Byte 2.. Nutzdaten
// Anfrage:  "<METHODE> <PFAD>[?ABFRAGE]\n<RUMPF>" als UTF-8, METHODE = GET, POST, PUT oder DELETE.
// Antwort:  2 Byte Statuscode (big endian), danach der Rumpf (meist JSON).

#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace phoneproto {

constexpr uint8_t kProtoVersion = 1;
constexpr uint8_t kFlagStart = 0x80;
constexpr uint8_t kFlagEnd = 0x40;
constexpr size_t kMaxRequest = 1500;      // Byte je Anfrage
constexpr size_t kMaxResponse = 24576;    // Byte je Antwort (Statuscode nicht mitgezaehlt)
constexpr uint32_t kAssembleTimeoutMs = 5000;   // Luecke zwischen zwei Rahmen einer Anfrage
constexpr size_t kMaxPath = 160;
constexpr uint32_t kPairWindowMs = 120000;      // Kopplungsfenster am Display
constexpr uint8_t kPairMaxFails = 5;            // falsche Codes, danach schliesst das Fenster
constexpr int kMaxPhones = 3;                   // gekoppelte Handys
constexpr size_t kKeyBytes = 16;

// Nutzdaten je Rahmen bei gegebener ATT-MTU (3 Byte ATT-Kopf und 2 Byte Rahmenkopf gehen ab).
inline size_t frameData(size_t mtu) {
  size_t n = mtu > 3 ? mtu - 3 : 20;
  if (n > 244) n = 244;
  return n > 2 ? n - 2 : 0;
}

// Setzt Rahmen einer Anfrage zusammen.
class Assembler {
 public:
  enum Result : uint8_t {
    Need,       // weitere Rahmen erwartet
    Complete,   // Anfrage vollstaendig: id(), data(), size()
    Dropped,    // Rahmen gehoerte zu keiner offenen Anfrage und wurde verworfen
    TooBig,     // Anfrage ueber kMaxRequest, verworfen
  };
  Result feed(const uint8_t* d, size_t n, uint32_t nowMs) {
    if (n < 2) return Dropped;
    const uint8_t flags = d[0];
    if (open_ && nowMs - lastMs_ > kAssembleTimeoutMs) reset();
    if (flags & kFlagStart) {   // ein neuer Anfang verwirft eine unvollstaendige Anfrage
      reset();
      open_ = true;
      id_ = d[1];
    } else if (!open_ || d[1] != id_) {
      return Dropped;
    }
    lastMs_ = nowMs;
    const size_t chunk = n - 2;
    if (len_ + chunk > kMaxRequest) { reset(); return TooBig; }
    memcpy(buf_ + len_, d + 2, chunk);
    len_ += chunk;
    if (flags & kFlagEnd) { open_ = false; done_ = true; return Complete; }
    return Need;
  }
  void reset() { open_ = false; done_ = false; len_ = 0; }
  bool open() const { return open_; }
  uint8_t id() const { return id_; }
  const uint8_t* data() const { return buf_; }
  size_t size() const { return len_; }
 private:
  uint8_t buf_[kMaxRequest + 1];
  size_t len_ = 0;
  uint32_t lastMs_ = 0;
  uint8_t id_ = 0;
  bool open_ = false, done_ = false;
};

// Die in einer Anfrage enthaltenen Teile. Zeiger zeigen in den Eingabepuffer (nicht kopiert).
struct Request {
  char method[8] = {};
  char path[kMaxPath] = {};          // ohne Abfrage
  const char* query = nullptr;       // hinter dem ?, nicht nullterminiert
  size_t queryLen = 0;
  const char* body = nullptr;
  size_t bodyLen = 0;
};

// Zerlegt "<METHODE> <PFAD>[?ABFRAGE]\n<RUMPF>". Der Pfad muss mit / beginnen.
inline bool parseRequest(const uint8_t* msg, size_t len, Request& r) {
  r = Request();
  const char* s = reinterpret_cast<const char*>(msg);
  size_t i = 0;
  while (i < len && s[i] != ' ' && s[i] != '\n') ++i;
  if (i == 0 || i >= len || s[i] != ' ' || i >= sizeof(r.method)) return false;
  memcpy(r.method, s, i);
  if (strcmp(r.method, "GET") && strcmp(r.method, "POST") && strcmp(r.method, "PUT") && strcmp(r.method, "DELETE"))
    return false;
  ++i;
  const size_t pathStart = i;
  while (i < len && s[i] != '\n' && s[i] != '?') ++i;
  const size_t pathLen = i - pathStart;
  if (pathLen == 0 || pathLen >= kMaxPath || s[pathStart] != '/') return false;
  memcpy(r.path, s + pathStart, pathLen);
  if (i < len && s[i] == '?') {
    ++i;
    const size_t q = i;
    while (i < len && s[i] != '\n') ++i;
    r.query = s + q; r.queryLen = i - q;
  }
  if (i < len && s[i] == '\n') { ++i; r.body = s + i; r.bodyLen = len - i; }
  for (size_t k = 0; k < pathLen; ++k)   // Steuerzeichen und Leerzeichen gehoeren nicht in den Pfad
    if (static_cast<unsigned char>(r.path[k]) <= ' ') return false;
  return true;
}

// Sucht in einer Abfrage "a=1&b=2" den Wert zu einem Namen. Kopiert ihn nullterminiert nach out.
inline bool queryValue(const char* query, size_t queryLen, const char* name, char* out, size_t outSize) {
  if (!query || !outSize) return false;
  const size_t nl = strlen(name);
  size_t i = 0;
  while (i < queryLen) {
    size_t e = i;
    while (e < queryLen && query[e] != '&') ++e;
    if (e - i > nl && !memcmp(query + i, name, nl) && query[i + nl] == '=') {
      const size_t vl = e - (i + nl + 1);
      if (vl >= outSize) return false;
      memcpy(out, query + i + nl + 1, vl);
      out[vl] = '\0';
      return true;
    }
    i = e + 1;
  }
  return false;
}

// Schneidet eine Antwort (Statuscode + Rumpf) in Rahmen.
class ResponseChunker {
 public:
  ResponseChunker(uint8_t id, uint16_t status, const uint8_t* body, size_t bodyLen, size_t dataPerFrame)
      : id_(id), status_(status), body_(body), bodyLen_(bodyLen), per_(dataPerFrame) {}
  bool done() const { return sent_ >= bodyLen_ + 2 && started_; }
  // Schreibt den naechsten Rahmen nach out (mindestens per_ + 2 Byte) und liefert dessen Laenge.
  size_t next(uint8_t* out) {
    if (per_ == 0) return 0;
    const size_t total = bodyLen_ + 2;
    const size_t take = (total - sent_) < per_ ? (total - sent_) : per_;
    out[0] = static_cast<uint8_t>((started_ ? 0 : kFlagStart) | ((sent_ + take >= total) ? kFlagEnd : 0));
    out[1] = id_;
    for (size_t k = 0; k < take; ++k) {
      const size_t pos = sent_ + k;
      out[2 + k] = pos == 0 ? static_cast<uint8_t>(status_ >> 8)
                 : pos == 1 ? static_cast<uint8_t>(status_ & 0xFF)
                 : body_[pos - 2];
    }
    sent_ += take;
    started_ = true;
    return take + 2;
  }
 private:
  uint8_t id_;
  uint16_t status_;
  const uint8_t* body_;
  size_t bodyLen_;
  size_t per_;
  size_t sent_ = 0;
  bool started_ = false;
};

// ---- Kopplung ----------------------------------------------------------------------------
// Das Display oeffnet auf Knopfdruck ein Kopplungsfenster und zeigt einen sechsstelligen Code.
// Wer ihn in der App eingibt, bekommt einen Schluessel (16 Byte), mit dem sich die App danach
// jedes Mal ausweist.

class PairingGate {
 public:
  enum Result : uint8_t { Ok, Closed, Wrong, Locked };
  void open(uint32_t nowMs, uint32_t code) {
    until_ = nowMs + kPairWindowMs; if (!until_) until_ = 1;
    code_ = code % 1000000; fails_ = 0; open_ = true;
  }
  void close() { open_ = false; }
  bool isOpen(uint32_t nowMs) const { return open_ && static_cast<int32_t>(until_ - nowMs) > 0; }
  uint32_t secondsLeft(uint32_t nowMs) const { return isOpen(nowMs) ? (until_ - nowMs + 999) / 1000 : 0; }
  uint32_t code() const { return code_; }
  // text: genau sechs Ziffern
  Result tryCode(uint32_t nowMs, const char* text) {
    if (!isOpen(nowMs)) return Closed;
    uint32_t v = 0; int n = 0;
    for (const char* p = text; p && *p; ++p, ++n) {
      if (*p < '0' || *p > '9' || n >= 6) { v = 0xFFFFFFFFu; break; }
      v = v * 10 + static_cast<uint32_t>(*p - '0');
    }
    if (n == 6 && v == code_) { open_ = false; return Ok; }
    if (++fails_ >= kPairMaxFails) { open_ = false; return Locked; }
    return Wrong;
  }
 private:
  uint32_t until_ = 0, code_ = 0;
  uint8_t fails_ = 0;
  bool open_ = false;
};

// Merkt sich die Schluessel der gekoppelten Handys.
class PhoneKeys {
 public:
  static constexpr size_t kBlob = kMaxPhones * kKeyBytes;
  int count() const { int c = 0; for (int i = 0; i < kMaxPhones; ++i) if (used_[i]) ++c; return c; }
  // Neuer Schluessel; ist die Liste voll, wird der aelteste ersetzt. Liefert den Platz.
  int add(const uint8_t key[kKeyBytes]) {
    int slot = -1;
    for (int i = 0; i < kMaxPhones; ++i) if (!used_[i]) { slot = i; break; }
    if (slot < 0) { slot = next_ % kMaxPhones; }
    memcpy(key_[slot], key, kKeyBytes); used_[slot] = true;
    next_ = static_cast<uint8_t>((slot + 1) % kMaxPhones);
    return slot;
  }
  bool check(const uint8_t key[kKeyBytes]) const {   // Vergleich in konstanter Zeit
    bool found = false;
    for (int i = 0; i < kMaxPhones; ++i) {
      uint8_t diff = 0;
      for (size_t k = 0; k < kKeyBytes; ++k) diff |= static_cast<uint8_t>(key_[i][k] ^ key[k]);
      if (used_[i] && !diff) found = true;
    }
    return found;
  }
  bool remove(const uint8_t key[kKeyBytes]) {
    bool gone = false;
    for (int i = 0; i < kMaxPhones; ++i) {
      uint8_t diff = 0;
      for (size_t k = 0; k < kKeyBytes; ++k) diff |= static_cast<uint8_t>(key_[i][k] ^ key[k]);
      if (used_[i] && !diff) { used_[i] = false; memset(key_[i], 0, kKeyBytes); gone = true; }
    }
    return gone;
  }
  void clear() { memset(key_, 0, sizeof(key_)); memset(used_, 0, sizeof(used_)); next_ = 0; }
  // Ablage im Flash: je Platz 16 Byte, ein leerer Platz besteht aus lauter Nullen.
  void toBlob(uint8_t out[kBlob]) const {
    for (int i = 0; i < kMaxPhones; ++i) memcpy(out + i * kKeyBytes, used_[i] ? key_[i] : zero_, kKeyBytes);
  }
  void fromBlob(const uint8_t in[kBlob]) {
    clear();
    for (int i = 0; i < kMaxPhones; ++i) {
      bool leer = true;
      for (size_t k = 0; k < kKeyBytes; ++k) if (in[i * kKeyBytes + k]) leer = false;
      if (!leer) { memcpy(key_[i], in + i * kKeyBytes, kKeyBytes); used_[i] = true; }
    }
  }
 private:
  uint8_t key_[kMaxPhones][kKeyBytes] = {};
  bool used_[kMaxPhones] = {};
  uint8_t next_ = 0;
  static constexpr uint8_t zero_[kKeyBytes] = {};
};

// Schluessel als 32 Hexzeichen (kleingeschrieben) und zurueck.
inline void keyToHex(const uint8_t key[kKeyBytes], char out[kKeyBytes * 2 + 1]) {
  static const char h[] = "0123456789abcdef";
  for (size_t i = 0; i < kKeyBytes; ++i) { out[2 * i] = h[key[i] >> 4]; out[2 * i + 1] = h[key[i] & 15]; }
  out[kKeyBytes * 2] = '\0';
}
inline bool keyFromHex(const char* hex, uint8_t key[kKeyBytes]) {
  if (!hex || strlen(hex) != kKeyBytes * 2) return false;
  for (size_t i = 0; i < kKeyBytes; ++i) {
    int v[2];
    for (int j = 0; j < 2; ++j) {
      const char c = hex[2 * i + j];
      v[j] = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
      if (v[j] < 0) return false;
    }
    key[i] = static_cast<uint8_t>(v[0] * 16 + v[1]);
  }
  return true;
}

// ---- Warnmeldung (eigenes Merkmal) ----------------------------------------------------------
// 9 Byte, Zahlen mit dem niedrigsten Byte zuerst: list_id, Aenderungszaehler, hoechste offene Stufe.
constexpr size_t kWarnBytes = 9;
struct WarnStand {
  uint32_t listId = 0;
  uint32_t zaehler = 0;
  uint8_t stufe = 0;
  uint32_t signatur = 0;
  bool bereit = false;

  // true: es hat sich etwas geaendert und angemeldete Handys sollen benachrichtigt werden.
  // Der erste Aufruf legt nur den Ausgangsstand fest; startWert verhindert, dass nach einem
  // Neustart derselbe Zaehlerstand fuer einen anderen Inhalt steht.
  bool setze(uint32_t id, uint32_t sig, uint8_t hoechste, uint32_t startWert) {
    if (!bereit) { bereit = true; listId = id; signatur = sig; stufe = hoechste; zaehler = startWert; return false; }
    if (id == listId && sig == signatur) return false;
    listId = id; signatur = sig; stufe = hoechste; ++zaehler;
    return true;
  }
  void paket(uint8_t out[kWarnBytes]) const {
    for (int b = 0; b < 4; ++b) { out[b] = (uint8_t)(listId >> (8 * b)); out[4 + b] = (uint8_t)(zaehler >> (8 * b)); }
    out[8] = stufe;
  }
};

}  // namespace phoneproto
