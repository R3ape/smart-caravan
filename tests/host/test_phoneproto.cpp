// Host-Test: Handy-Protokoll (Rahmen, Zerlegung, Kopplung). Die Pruefwerte stehen auch in
// docs/HANDY-PROTOKOLL.md; die Python-Referenz (docs/beispiele/handy_protokoll.py) muss dieselben ergeben.
#include <cstdio>
#include <cstring>
#include <string>
#include "PhoneProto.h"

static int fehler = 0;
#define PRUEFE(bed) do { if (!(bed)) { std::printf("FEHLER Zeile %d: %s\n", __LINE__, #bed); ++fehler; } } while (0)
using namespace phoneproto;

static std::string hex(const uint8_t* d, size_t n) {
  static const char h[] = "0123456789abcdef"; std::string s;
  for (size_t i = 0; i < n; ++i) { s += h[d[i] >> 4]; s += h[d[i] & 15]; }
  return s;
}

int main() {
  // Rahmengroesse je MTU
  PRUEFE(frameData(23) == 18); PRUEFE(frameData(185) == 180); PRUEFE(frameData(517) == 242); PRUEFE(frameData(3) == 18);

  // Anfrage zerlegen
  { const char* m = "GET /api/telemetry"; Request r;
    PRUEFE(parseRequest((const uint8_t*)m, strlen(m), r) && !strcmp(r.method, "GET") && !strcmp(r.path, "/api/telemetry") && r.bodyLen == 0 && !r.query); }
  { const char* m = "GET /api/history?days=7"; Request r; char v[8];
    PRUEFE(parseRequest((const uint8_t*)m, strlen(m), r) && !strcmp(r.path, "/api/history") && r.queryLen == 6);
    PRUEFE(queryValue(r.query, r.queryLen, "days", v, sizeof(v)) && !strcmp(v, "7"));
    PRUEFE(!queryValue(r.query, r.queryLen, "day", v, sizeof(v))); }
  { const char* m = "PUT /api/config/brightness\n{\"value\":70}"; Request r;
    PRUEFE(parseRequest((const uint8_t*)m, strlen(m), r) && !strcmp(r.method, "PUT") && r.bodyLen == 12 && !memcmp(r.body, "{\"value\":70}", 12)); }
  { const char* m = "POST /api/login?x=1&days=3\n{\"password\":\"a b\"}"; Request r; char v[8];
    PRUEFE(parseRequest((const uint8_t*)m, strlen(m), r) && queryValue(r.query, r.queryLen, "days", v, sizeof(v)) && !strcmp(v, "3") && r.bodyLen == 18); }
  // Ungueltig: Methode, fehlender Pfad, Pfad ohne /, Leerzeichen im Pfad, nur Methode
  const char* schlecht[] = {"FETCH /x", "GET", "GET ", "GET api/x", "GET /a b", "get /x", "GET /x y\n{}", "", " /x", "GET\n/x"};
  for (const char* m : schlecht) { Request r; PRUEFE(!parseRequest((const uint8_t*)m, strlen(m), r)); }

  // Zusammensetzen: mehrere Rahmen
  { Assembler a; const uint8_t f1[] = {0x80, 7, 'G', 'E', 'T', ' '}, f2[] = {0x00, 7, '/', 'a'}, f3[] = {0x40, 7, 'p', 'i'};
    PRUEFE(a.feed(f1, sizeof(f1), 0) == Assembler::Need); PRUEFE(a.feed(f2, sizeof(f2), 10) == Assembler::Need);
    PRUEFE(a.feed(f3, sizeof(f3), 20) == Assembler::Complete); PRUEFE(a.id() == 7 && a.size() == 8 && !memcmp(a.data(), "GET /api", 8)); }
  // Einzelrahmen
  { Assembler a; const uint8_t f[] = {0xC0, 3, 'X'}; PRUEFE(a.feed(f, sizeof(f), 0) == Assembler::Complete && a.id() == 3 && a.size() == 1); }
  // Fremde Kennung, Rahmen ohne Anfang, zu kurzer Rahmen
  { Assembler a; const uint8_t s[] = {0x80, 1, 'a'}, fremd[] = {0x40, 2, 'b'}, lose[] = {0x40, 1, 'c'};
    PRUEFE(a.feed(lose, sizeof(lose), 0) == Assembler::Dropped);
    PRUEFE(a.feed(s, sizeof(s), 0) == Assembler::Need); PRUEFE(a.feed(fremd, sizeof(fremd), 1) == Assembler::Dropped);
    PRUEFE(a.feed(lose, sizeof(lose), 2) == Assembler::Complete && a.size() == 2);
    const uint8_t kurz[] = {0xC0}; PRUEFE(a.feed(kurz, 1, 3) == Assembler::Dropped); }
  // Ein neuer Anfang verwirft die halbe Anfrage; Zeitueberschreitung ebenso
  { Assembler a; const uint8_t s1[] = {0x80, 1, 'a'}, s2[] = {0xC0, 2, 'z'}, rest[] = {0x40, 1, 'b'};
    a.feed(s1, sizeof(s1), 0); PRUEFE(a.feed(s2, sizeof(s2), 1) == Assembler::Complete && a.id() == 2 && a.size() == 1);
    Assembler b; b.feed(s1, sizeof(s1), 0); PRUEFE(b.feed(rest, sizeof(rest), 6000) == Assembler::Dropped); }
  // Zu gross
  { Assembler a; uint8_t f[200]; memset(f, 'x', sizeof(f)); f[0] = 0x80; f[1] = 9; Assembler::Result r = Assembler::Need;
    for (int i = 0; i < 12 && r == Assembler::Need; ++i) { r = a.feed(f, sizeof(f), 0); f[0] = 0x00; }
    PRUEFE(r == Assembler::TooBig && !a.open()); }

  // Antwort in Rahmen: Pruefwerte (auch im Handbuch)
  { const char* body = "{\"ok\":true}"; uint8_t out[32];
    ResponseChunker c(5, 200, (const uint8_t*)body, strlen(body), 8);
    std::string alle; int n = 0;
    while (!c.done()) { const size_t l = c.next(out); alle += hex(out, l) + " "; ++n; }
    PRUEFE(n == 2);
    PRUEFE(alle == "800500c87b226f6b223a 4005747275657d ");
    std::printf("Rahmen: %s\n", alle.c_str()); }
  { uint8_t out[32]; ResponseChunker c(1, 404, nullptr, 0, 8);   // leerer Rumpf: ein Rahmen mit dem Statuscode
    const size_t l = c.next(out); PRUEFE(l == 4 && out[0] == 0xC0 && out[1] == 1 && out[2] == 0x01 && out[3] == 0x94 && c.done()); }
  { // Rundlauf: Antwort zerlegen und wieder zusammensetzen, mit verschiedenen Rahmengroessen
    std::string body; for (int i = 0; i < 3000; ++i) body += (char)('a' + i % 26);
    for (size_t per : {1u, 5u, 18u, 100u, 180u, 242u}) {
      ResponseChunker c(42, 200, (const uint8_t*)body.data(), body.size(), per); uint8_t out[300]; std::string zus; int rahmen = 0; bool ende = false;
      while (!c.done()) { const size_t l = c.next(out); ++rahmen; if (rahmen == 1) PRUEFE(out[0] & kFlagStart); ende = out[0] & kFlagEnd; zus.append((char*)out + 2, l - 2); PRUEFE(out[1] == 42 && l <= per + 2); }
      PRUEFE(ende && zus.size() == body.size() + 2 && (uint8_t)zus[0] == 0 && (uint8_t)zus[1] == 200 && zus.substr(2) == body);
    } }

  // Kopplungsfenster
  { PairingGate g; PRUEFE(!g.isOpen(0) && g.tryCode(0, "123456") == PairingGate::Closed);
    g.open(1000, 7); PRUEFE(g.isOpen(1000) && g.code() == 7 && g.secondsLeft(1000) == 120);
    PRUEFE(g.tryCode(2000, "000008") == PairingGate::Wrong); PRUEFE(g.tryCode(2000, "7") == PairingGate::Wrong);
    PRUEFE(g.tryCode(2000, "0000070") == PairingGate::Wrong); PRUEFE(g.tryCode(2000, "00000a") == PairingGate::Wrong);
    PRUEFE(g.tryCode(2000, "000007") == PairingGate::Ok && !g.isOpen(2000)); PRUEFE(g.tryCode(2000, "000007") == PairingGate::Closed); }
  { PairingGate g; g.open(0, 123456);   // fuenf falsche Codes sperren, auch der richtige geht dann nicht mehr
    for (int i = 0; i < 4; ++i) PRUEFE(g.tryCode(10, "999999") == PairingGate::Wrong);
    PRUEFE(g.tryCode(10, "999999") == PairingGate::Locked); PRUEFE(g.tryCode(10, "123456") == PairingGate::Closed); }
  { PairingGate g; g.open(0, 5); PRUEFE(g.isOpen(119999) && !g.isOpen(120000) && g.tryCode(120001, "000005") == PairingGate::Closed);
    PairingGate h; h.open(0xFFFFFF00u, 1); PRUEFE(h.isOpen(0xFFFFFF10u) && h.isOpen(10) && !h.isOpen(200000)); }   // Zaehlerumlauf
  { PairingGate g; g.open(0, 1234567); PRUEFE(g.code() == 234567); }   // nur sechs Stellen

  // Schluessel
  { PhoneKeys k; uint8_t a[16], b[16], c[16], d[16]; for (int i = 0; i < 16; ++i) { a[i] = (uint8_t)i + 1; b[i] = (uint8_t)i + 40; c[i] = (uint8_t)i + 80; d[i] = (uint8_t)i + 120; }
    PRUEFE(k.count() == 0 && !k.check(a));
    k.add(a); k.add(b); PRUEFE(k.count() == 2 && k.check(a) && k.check(b) && !k.check(c));
    k.add(c); PRUEFE(k.count() == 3);
    k.add(d); PRUEFE(k.count() == 3 && !k.check(a) && k.check(d));          // voll: der aelteste weicht
    PRUEFE(k.remove(b) && !k.check(b) && k.count() == 2 && !k.remove(b));
    uint8_t blob[PhoneKeys::kBlob]; k.toBlob(blob); PhoneKeys z; z.fromBlob(blob); PRUEFE(z.count() == 2 && z.check(c) && z.check(d) && !z.check(b));
    k.clear(); PRUEFE(k.count() == 0 && !k.check(c));
    uint8_t leer[PhoneKeys::kBlob] = {}; PhoneKeys y; y.fromBlob(leer); PRUEFE(y.count() == 0);
    uint8_t nullKey[16] = {}; PRUEFE(!y.check(nullKey)); }                  // ein leerer Platz passt nie
  { uint8_t key[16]; for (int i = 0; i < 16; ++i) key[i] = (uint8_t)(i * 17); char h[33]; keyToHex(key, h);
    PRUEFE(!strcmp(h, "00112233445566778899aabbccddeeff")); uint8_t back[16]; PRUEFE(keyFromHex(h, back) && !memcmp(back, key, 16));
    PRUEFE(keyFromHex("00112233445566778899AABBCCDDEEFF", back) && !memcmp(back, key, 16));
    PRUEFE(!keyFromHex("0011", back) && !keyFromHex("zz112233445566778899aabbccddeeff", back) && !keyFromHex(nullptr, back)); }

  { WarnStand w;                                          // Warnmeldung
    PRUEFE(!w.setze(0x11223344u, 7, 0, 100));             // Ausgangsstand meldet nichts
    PRUEFE(!w.setze(0x11223344u, 7, 0, 999));             // ohne Aenderung nichts
    PRUEFE(w.setze(0x11223344u, 8, 3, 999) && w.zaehler == 101);
    uint8_t p[kWarnBytes]; w.paket(p);
    PRUEFE(hex(p, sizeof(p)) == "443322116500000003");
    PRUEFE(w.setze(0x55u, 8, 3, 0) && w.zaehler == 102); }   // neue Listenkennung zaehlt auch

  if (fehler) { std::printf("%d Fehler\n", fehler); return 1; }
  std::printf("test_phoneproto: alle Pruefungen bestanden\n");
  return 0;
}
