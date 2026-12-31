#pragma once
// Abfahrts-Checkliste: Standardpunkte, eigene Punkte, ausblenden, abhaken.
// Reine Logik ohne Flash und Anzeige (tests/host/test_checkliste.cpp).
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace check {

struct Standard { const char* id; const char* name; };
// Reihenfolge nie aendern und nur hinten ergaenzen: die Haken sind als Bitmaske gespeichert.
inline constexpr Standard kStandard[] = {
    {"truma", "Truma-Heizung aus"},
    {"gas_zu", "Gasflasche zu"},
    {"landstrom", "Landstrom getrennt, Kabel verstaut"},
    {"fenster", "Fenster und Dachluken zu"},
    {"schraenke", "Schr\xC3\xA4nke und T\xC3\xBCren verriegelt"},
    {"kuehlschrank", "K\xC3\xBChlschrank f\xC3\xBCr die Fahrt eingestellt"},
    {"wasser", "Wasser gepr\xC3\xBC" "ft oder abgelassen"},
    {"stuetzen", "St\xC3\xBCtzen hoch"},
    {"stuetzrad", "St\xC3\xBCtzrad hoch und fest"},
    {"kupplung", "Kupplung eingerastet, Abrei\xC3\x9Fseil dran"},
    {"stecker", "Stecker verbunden, Beleuchtung gepr\xC3\xBC" "ft"},
    {"reifen", "Reifendruck gepr\xC3\xBC" "ft"},
    {"handbremse", "Handbremse gel\xC3\xB6st"},
    {"vorzelt", "Vorzelt, Trittstufe und Keile verstaut"},
};
constexpr int kAnzahlStandard = sizeof(kStandard) / sizeof(kStandard[0]);
constexpr int kLandstrom = 2;
constexpr int kEigeneMax = 10;
constexpr int kNameMax = 48;   // Byte einschliesslich Ende

enum class Strom : uint8_t { NichtEingerichtet, Verbunden, VermutlichGetrennt };

#pragma pack(push, 1)
struct Eigen {
  uint16_t nr = 0;          // 0 = frei
  uint8_t an = 0, aus = 0;  // abgehakt, ausgeblendet
  char name[kNameMax] = {};
};
#pragma pack(pop)

struct Punkt {
  char id[14] = {};
  const char* name = "";
  bool an = false, aus = false, eigen = false, gesperrt = false;
};

class Liste {
 public:
  uint32_t an = 0, aus = 0;      // Standardpunkte: abgehakt, ausgeblendet
  Eigen eigene[kEigeneMax];
  uint16_t naechsteNr = 1;

  void setzeStrom(Strom s) {
    if (s == strom_) return;
    strom_ = s;
    ++version_;
  }
  Strom strom() const { return strom_; }
  // Solange der Shelly antwortet, bleibt der Landstrom-Punkt offen.
  bool haengtAmStrom() const { return strom_ == Strom::Verbunden && (an & (1u << kLandstrom)); }
  uint32_t version() const { return version_; }

  int anzahl() const {
    int n = kAnzahlStandard;
    for (const Eigen& e : eigene) if (e.nr) ++n;
    return n;
  }

  bool punkt(int i, Punkt& p) const {
    p = Punkt();
    if (i < 0) return false;
    if (i < kAnzahlStandard) {
      snprintf(p.id, sizeof(p.id), "%s", kStandard[i].id);
      p.name = kStandard[i].name;
      p.an = an & (1u << i);
      p.aus = aus & (1u << i);
      if (i == kLandstrom && strom_ == Strom::Verbunden) { p.an = false; p.gesperrt = true; }
      return true;
    }
    int k = i - kAnzahlStandard;
    for (const Eigen& e : eigene) {
      if (!e.nr) continue;
      if (k--) continue;
      snprintf(p.id, sizeof(p.id), "c%u", static_cast<unsigned>(e.nr));
      p.name = e.name;
      p.an = e.an; p.aus = e.aus; p.eigen = true;
      return true;
    }
    return false;
  }

  // false: unbekannte ID oder gesperrt (Landstrom noch verbunden).
  bool hake(const char* id, bool wert) {
    const int s = standard(id);
    if (s >= 0) {
      if (s == kLandstrom && wert && strom_ == Strom::Verbunden) return false;
      return setze(an, s, wert);
    }
    Eigen* e = eigener(id);
    if (!e) return false;
    if (e->an != wert) { e->an = wert; ++version_; }
    return true;
  }
  bool blende(const char* id, bool versteckt) {
    const int s = standard(id);
    if (s >= 0) return setze(aus, s, versteckt);
    Eigen* e = eigener(id);
    if (!e) return false;
    if (e->aus != versteckt) { e->aus = versteckt; ++version_; }
    return true;
  }

  // Eigener Punkt. false: leer, zu lang, Steuerzeichen oder Liste voll.
  bool neu(const char* name) {
    if (!name) return false;
    while (*name == ' ') ++name;
    size_t n = strlen(name);
    while (n && name[n - 1] == ' ') --n;
    if (!n || n >= kNameMax) return false;
    for (size_t i = 0; i < n; ++i) if (static_cast<unsigned char>(name[i]) < 32) return false;
    for (Eigen& e : eigene) {
      if (e.nr) continue;
      e = Eigen();
      e.nr = naechsteNr++;
      memcpy(e.name, name, n);
      ++version_;
      return true;
    }
    return false;
  }
  bool loesche(const char* id) {
    Eigen* e = eigener(id);
    if (!e) return false;
    *e = Eigen();
    ++version_;
    return true;
  }
  void zuruecksetzen() {
    an = 0;
    for (Eigen& e : eigene) e.an = 0;
    ++version_;
  }

  // Fortschritt ueber die sichtbaren Punkte.
  void fortschritt(int& fertig, int& gesamt) const {
    fertig = gesamt = 0;
    Punkt p;
    for (int i = 0; i < anzahl(); ++i) {
      if (!punkt(i, p) || p.aus) continue;
      ++gesamt;
      if (p.an) ++fertig;
    }
  }

 private:
  static int standard(const char* id) {
    for (int i = 0; i < kAnzahlStandard; ++i)
      if (id && !strcmp(id, kStandard[i].id)) return i;
    return -1;
  }
  Eigen* eigener(const char* id) {
    if (!id || id[0] != 'c' || !id[1]) return nullptr;
    unsigned nr = 0;
    for (const char* c = id + 1; *c; ++c) {
      if (*c < '0' || *c > '9' || nr > 65535) return nullptr;
      nr = nr * 10 + (*c - '0');
    }
    for (Eigen& e : eigene) if (e.nr && e.nr == nr) return &e;
    return nullptr;
  }
  bool setze(uint32_t& maske, int bit, bool wert) {
    const uint32_t neu = wert ? (maske | (1u << bit)) : (maske & ~(1u << bit));
    if (neu != maske) { maske = neu; ++version_; }
    return true;
  }
  Strom strom_ = Strom::NichtEingerichtet;
  uint32_t version_ = 0;
};

}  // namespace check
