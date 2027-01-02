#pragma once
// Zentrale Warnliste: Lebenslauf jeder Warnung (Mindestdauer, Abklingen, Quittieren, Wiederkehr).
// Reine C++-Logik ohne Arduino, damit sie am Rechner getestet wird (tests/host/test_warnungen.cpp).
// Ob eine Bedingung gerade zutrifft, entscheidet WarnRegeln.h - hier geht es nur um das Danach.
#include <stdint.h>
#include <string.h>

namespace warn {

enum class Stufe : uint8_t { Keine = 0, Hinweis = 1, Warnung = 2, Alarm = 3 };

// Reihenfolge ist frei aenderbar: gespeichert und uebertragen wird immer der Text aus kId.
enum class Id : uint8_t {
  Frost = 0, Landstrom, Co2, Feuchte, GasNiedrig, GasSensorBatterie, BatterieReserve, SensorOffline,
  ModulInnen, ModulAussen, ModulVorzelt, ModulWasser, ModulWaage, ModulBms, ModulVictron,
  ModulLandstrom, ModulGas,
  LadegeraetLaedtNicht, LadeplugOffline,
  Anzahl
};
constexpr uint8_t kAnzahl = static_cast<uint8_t>(Id::Anzahl);

inline const char* idText(Id id) {
  static const char* const kId[kAnzahl] = {
      "frost", "landstrom_last", "co2", "feuchte", "gas_niedrig", "gas_sensor_batterie",
      "batterie_reserve", "sensor_offline", "modul_innen", "modul_aussen", "modul_vorzelt",
      "modul_wasser", "modul_waage", "modul_bms", "modul_victron", "modul_landstrom", "modul_gas",
      "ladegeraet_laedt_nicht", "ladeplug_offline"};
  const uint8_t i = static_cast<uint8_t>(id);
  return i < kAnzahl ? kId[i] : "";
}

inline Id idAus(const char* text) {
  for (uint8_t i = 0; i < kAnzahl; ++i)
    if (text && !strcmp(text, idText(static_cast<Id>(i)))) return static_cast<Id>(i);
  return Id::Anzahl;
}

// Was die Regel im aktuellen Takt sagt.
struct Eingang {
  bool vorhanden = false;       // Funktion ist eingerichtet; false = Pruefung gibt es nicht
  bool daten = false;           // Messwerte aktuell und gueltig
  Stufe stufe = Stufe::Keine;   // nur bei daten == true ausgewertet
  uint32_t anMs[3] = {0, 0, 0}; // Mindestdauer fuer Hinweis, Warnung, Alarm
  uint32_t ausMs = 0;           // so lange muss die Bedingung weg sein, bevor herabgestuft wird
};

struct Zustand {
  Stufe stufe = Stufe::Keine;   // aktive Stufe; Keine = nicht aktiv
  bool vorhanden = false;
  bool keineDaten = false;
  bool quittiert = false;
  uint32_t seq = 0;             // neue Nummer bei jedem neuen Auftreten und jeder Hochstufung
  uint32_t startEpoch = 0;      // Unixzeit, 0 = beim Beginn keine Uhrzeit bekannt
  uint32_t startUptimeS = 0;    // Sekunden seit Start des Displays
  bool aktiv() const { return stufe != Stufe::Keine; }
};

// Gemerkter Zustand ueber einen Neustart: nur aktive Warnungen.
struct Merker {
  uint8_t stufe = 0;
  bool quittiert = false;
  uint32_t seq = 0;
  uint32_t startEpoch = 0;
};

class Liste {
 public:
  const Zustand& zustand(Id id) const { return z_[idx(id)]; }
  uint32_t naechsteSeq() const { return seq_; }
  void setzeNaechsteSeq(uint32_t s) { if (s > seq_) seq_ = s; }

  // Aenderungszaehler: steigt, wenn sich etwas Sichtbares oder zu Speicherndes aendert.
  uint32_t version() const { return version_; }

  // Nach dem Start: die vor dem Neustart aktive Warnung bekannt machen. Sie wird erst wieder
  // aktiv, wenn die Bedingung erneut zutrifft, behaelt dann aber Nummer und Quittierung.
  void erinnere(Id id, const Merker& m) {
    if (id >= Id::Anzahl || m.stufe == 0 || m.stufe > 3) return;
    merker_[idx(id)] = m;
    setzeNaechsteSeq(m.seq + 1);
  }

  // Was gespeichert werden soll: aktive Warnungen und noch nicht bestaetigte Erinnerungen.
  bool zuMerken(Id id, Merker& m) const {
    const Zustand& z = z_[idx(id)];
    if (z.aktiv()) {
      m.stufe = static_cast<uint8_t>(z.stufe); m.quittiert = z.quittiert;
      m.seq = z.seq; m.startEpoch = z.startEpoch;
      return true;
    }
    if (merker_[idx(id)].stufe) { m = merker_[idx(id)]; return true; }
    return false;
  }

  void takt(Id id, const Eingang& e, uint32_t nowMs, uint32_t epoch) {
    const uint8_t i = idx(id);
    Zustand& z = z_[i];
    Lauf& l = lauf_[i];
    if (!e.vorhanden) {   // abgeschaltet: restlos vergessen
      if (z.aktiv() || z.vorhanden) ++version_;
      z = Zustand(); l = Lauf(); merker_[i] = Merker();
      return;
    }
    if (!z.vorhanden) { z.vorhanden = true; ++version_; }
    if (!e.daten) {       // weder ausloesen noch entwarnen
      l = Lauf();
      if (!z.keineDaten) { z.keineDaten = true; ++version_; }
      return;
    }
    if (z.keineDaten) { z.keineDaten = false; ++version_; }

    const uint8_t soll = static_cast<uint8_t>(e.stufe);
    for (uint8_t s = 1; s <= 3; ++s) {
      if (soll >= s) { if (!l.laeuft[s - 1]) { l.laeuft[s - 1] = true; l.seit[s - 1] = nowMs; } }
      else l.laeuft[s - 1] = false;
    }
    uint8_t erreicht = 0;
    for (uint8_t s = 1; s <= 3; ++s)
      if (l.laeuft[s - 1] && nowMs - l.seit[s - 1] >= e.anMs[s - 1]) erreicht = s;

    const uint8_t aktiv = static_cast<uint8_t>(z.stufe);
    if (erreicht > aktiv) {
      const Merker m = merker_[i];
      merker_[i] = Merker();
      if (!z.aktiv() && m.stufe && erreicht <= m.stufe) {   // dasselbe Problem wie vor dem Neustart
        z.quittiert = m.quittiert; z.seq = m.seq; z.startEpoch = m.startEpoch;
        z.startUptimeS = nowMs / 1000;
      } else {
        if (!z.aktiv()) { z.startEpoch = epoch; z.startUptimeS = nowMs / 1000; }
        z.quittiert = false;
        z.seq = seq_++;
      }
      z.stufe = static_cast<Stufe>(erreicht);
      l.unter = false;
      ++version_;
    } else if (soll < aktiv) {
      if (!l.unter) { l.unter = true; l.unterSeit = nowMs; }
      if (nowMs - l.unterSeit >= e.ausMs) {
        z.stufe = static_cast<Stufe>(soll);
        if (soll == 0) { z.quittiert = false; z.seq = 0; z.startEpoch = 0; z.startUptimeS = 0; }
        l.unter = false;
        ++version_;
      }
    } else {
      l.unter = false;
    }
    // Die Bedingung ist nachweislich weg: eine Erinnerung von vor dem Neustart verfaellt.
    if (soll == 0) merker_[i] = Merker();
  }

  bool quittiere(Id id) {
    if (id >= Id::Anzahl) return false;
    Zustand& z = z_[idx(id)];
    if (!z.aktiv()) return false;
    if (!z.quittiert) { z.quittiert = true; ++version_; }
    return true;
  }

  // Zahl am Symbol: aktiv und noch nicht quittiert.
  uint8_t offen() const {
    uint8_t n = 0;
    for (const Zustand& z : z_) if (z.aktiv() && !z.quittiert) ++n;
    return n;
  }
  Stufe hoechsteOffen() const {
    Stufe s = Stufe::Keine;
    for (const Zustand& z : z_) if (z.aktiv() && !z.quittiert && z.stufe > s) s = z.stufe;
    return s;
  }

  // Aktive Warnungen fuer die Anzeige: unquittierte zuerst, darin die hoechste Stufe oben,
  // bei gleicher Stufe die juengste. Liefert die Anzahl.
  uint8_t sortiert(Id* aus) const {
    uint8_t n = 0;
    for (uint8_t i = 0; i < kAnzahl; ++i) {
      if (!z_[i].aktiv()) continue;
      uint8_t k = n++;
      while (k > 0 && vor(i, static_cast<uint8_t>(aus[k - 1]))) { aus[k] = aus[k - 1]; --k; }
      aus[k] = static_cast<Id>(i);
    }
    return n;
  }

 private:
  struct Lauf {
    bool laeuft[3] = {false, false, false};
    uint32_t seit[3] = {0, 0, 0};
    bool unter = false;
    uint32_t unterSeit = 0;
  };
  static uint8_t idx(Id id) { return id < Id::Anzahl ? static_cast<uint8_t>(id) : 0; }
  bool vor(uint8_t a, uint8_t b) const {
    const Zustand& x = z_[a];
    const Zustand& y = z_[b];
    if (x.quittiert != y.quittiert) return !x.quittiert;
    if (x.stufe != y.stufe) return x.stufe > y.stufe;
    return x.seq > y.seq;
  }

  Zustand z_[kAnzahl];
  Lauf lauf_[kAnzahl];
  Merker merker_[kAnzahl];
  uint32_t seq_ = 1;
  uint32_t version_ = 0;
};

// Fingerabdruck dessen, was eine App melden wuerde: welche Warnungen offen sind, mit welcher
// Nummer, Stufe und ob quittiert. Messausfaelle allein zaehlen nicht.
inline uint32_t signatur(const Liste& l) {
  uint32_t h = 2166136261UL;   // FNV-1a
  auto dazu = [&h](uint32_t w) { for (int b = 0; b < 4; ++b) { h ^= (w >> (8 * b)) & 0xFF; h *= 16777619UL; } };
  for (uint8_t i = 0; i < kAnzahl; ++i) {
    const Zustand& z = l.zustand(static_cast<Id>(i));
    if (!z.aktiv()) continue;
    dazu(i); dazu(z.seq); dazu(static_cast<uint32_t>(z.stufe)); dazu(z.quittiert ? 1 : 0);
  }
  return h;
}

}  // namespace warn
