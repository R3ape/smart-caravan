#include "Warnzentrale.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <esp_random.h>
#include <math.h>
#include <string.h>
#include <time.h>

#include "BleLink.h"
#include "DeviceApi.h"
#include "Feuchte.h"
#include "GasBatterie.h"
#include "I18n.h"
#include "LadeSteuerung.h"
#include "SystemStatus.h"
#include "Testmodus.h"
#include "WarnRegeln.h"

using warn::Eingang;
using warn::Id;
using warn::Stufe;

namespace {

warn::Liste g_liste;
Preferences g_speicher;
bool g_offen = false;
uint32_t g_listenId = 0;       // neu nach Werkseinstellungen; die App erkennt daran frische Nummern
uint32_t g_gespeichert = 0;    // zuletzt gesicherte Version der Liste
SystemStatusReport g_status{};
warnz::Einstellungen g_einst;

#pragma pack(push, 1)
struct Satz {
  char id[28];      // "ladegeraet_laedt_nicht" passt nicht in die fruehere Laenge 22
  uint8_t stufe, quittiert;
  uint32_t seq, start;
};
struct SatzAlt {    // Format bis Cockpit 2.6.1, Schluessel "merk"
  char id[22];
  uint8_t stufe, quittiert;
  uint32_t seq, start;
};
#pragma pack(pop)

void erinnere(char* id, size_t n, uint8_t stufe, uint8_t quittiert, uint32_t seq, uint32_t start) {
  id[n - 1] = '\0';
  warn::Merker m;
  m.stufe = stufe; m.quittiert = quittiert != 0;
  m.seq = seq; m.startEpoch = start;
  g_liste.erinnere(warn::idAus(id), m);
}

void sichern() {
  if (!g_offen || g_liste.version() == g_gespeichert) return;
  g_gespeichert = g_liste.version();
  Satz neu[warn::kAnzahl];
  size_t n = 0;
  for (uint8_t i = 0; i < warn::kAnzahl; ++i) {
    warn::Merker m;
    if (!g_liste.zuMerken(static_cast<Id>(i), m)) continue;
    Satz& s = neu[n++];
    memset(&s, 0, sizeof(s));
    strncpy(s.id, warn::idText(static_cast<Id>(i)), sizeof(s.id) - 1);
    s.stufe = m.stufe; s.quittiert = m.quittiert ? 1 : 0;
    s.seq = m.seq; s.start = m.startEpoch;
  }
  // Flash nur beschreiben, wenn sich der Inhalt wirklich geaendert hat.
  Satz alt[warn::kAnzahl];
  const size_t altN = g_speicher.getBytes("merk2", alt, sizeof(alt)) / sizeof(Satz);
  if (altN != n || memcmp(alt, neu, n * sizeof(Satz)) != 0) {
    if (n) g_speicher.putBytes("merk2", neu, n * sizeof(Satz));
    else g_speicher.remove("merk2");
    g_speicher.remove("merk");
  }
  if (g_speicher.getUInt("seq", 1) != g_liste.naechsteSeq()) g_speicher.putUInt("seq", g_liste.naechsteSeq());
}

bool gueltig(Module m) {
  const ModState s = g_status.modules[static_cast<int>(m)].state;
  return s == ModState::Ok || s == ModState::Stale;
}
bool eingeschaltet(Module m) { return g_status.modules[static_cast<int>(m)].state != ModState::Disabled; }

feuchte::Lage feuchteLage(const Telemetry& t) {
  return feuchte::bewerten(isfinite(t.feuchteTempC) ? t.feuchteTempC : t.insideC, t.humidity, t.outsideC);
}

uint8_t gasQuelle(const Telemetry& t) { return t.gasReportKnown ? t.gasSource : deviceGasSource(); }

// Gaswerte sind nur aktuell, solange sie auch ankommen: von der Sensor-Box oder selbst gelesen.
bool gasAktuell(const Telemetry& t) { return t.sensorOnline || deviceGasReader() == 1; }

warnregel::LandstromWerte landstromWerte(const Telemetry& t) {
  warnregel::LandstromWerte w;
  w.stromBekannt = t.shoreCurrentKnown;
  w.stromA = t.shoreCurrent;
  w.leistungW = t.shoreW;
  w.spannungV = t.shoreVoltage;
  return w;
}

warnregel::FrostWerte frostWerte(const Telemetry& t) {
  warnregel::FrostWerte w;
  w.tankAussen = g_einst.tankAussen;
  if (gueltig(Module::Inside)) w.innenC = t.insideC;
  if (gueltig(Module::Outside)) w.aussenC = t.outsideC;
  if (gueltig(Module::Water)) w.wasserProzent = t.waterPercent;
  return w;
}

Eingang regel(Id id, const Telemetry& t) {
  using warnregel::eingang;
  using warnregel::kMin;
  using warnregel::kSek;
  const Stufe bisher = g_liste.zustand(id).stufe;
  switch (id) {
    case Id::Frost: {
      warnregel::FrostGrenzen g;
      g.hinweisAussenC = g_einst.frostHinweisC;
      g.warnungC = g_einst.frostWarnungC;
      g.alarmC = g_einst.frostAlarmC;
      Eingang e = warnregel::frost(frostWerte(t), g, bisher);
      e.vorhanden = eingeschaltet(Module::Inside) || eingeschaltet(Module::Outside);
      return e;
    }
    case Id::Landstrom: {
      // Nur warnen: der Shelly wird nie geschaltet.
      Eingang e = warnregel::landstrom(warnz::landstromStromA(t), g_einst.absicherungA, bisher);
      // Autark ohne Landstrom gibt es nichts zu pruefen - auch kein "keine Daten".
      e.vorhanden = t.shoreConfigured && eingeschaltet(Module::Shore) && !(g_einst.autark && !t.shoreOnline);
      return e;
    }
    case Id::Co2: {
      // Ohne Sensor gibt es keine Meldung; ein veralteter Wert entwarnt nicht.
      Eingang e = warnregel::co2(co2Gueltig(t), t.co2Ppm, bisher);
      e.vorhanden = t.co2Known && t.co2State != CO2_STATE_MISSING && t.co2State != CO2_STATE_OFF;
      return e;
    }
    case Id::Feuchte: {
      Eingang e = eingang(kMin, kMin, kMin, kMin);
      // Ohne Feuchtefuehler (BMP280) gibt es diese Pruefung nicht.
      e.vorhanden = eingeschaltet(Module::Inside) && isfinite(t.humidity) && t.humidity > 0;
      const feuchte::Lage l = feuchteLage(t);
      e.daten = l.stufe != feuchte::Stufe::Unbekannt && gueltig(Module::Inside) && gueltig(Module::Outside);
      if (l.stufe == feuchte::Stufe::Warnung) e.stufe = Stufe::Warnung;
      if (l.stufe == feuchte::Stufe::Akut) e.stufe = Stufe::Alarm;
      return e;
    }
    case Id::GasNiedrig: {
      Eingang e = eingang(kMin, kMin, kMin, kMin);
      int grenze = 0, batt = 0;
      deviceLoadGasWarn(grenze, batt);
      e.vorhanden = eingeschaltet(Module::Gas) && gasQuelle(t) != GAS_SRC_OFF && grenze > 0;
      e.daten = (t.gasKgKnown || t.gasKnown) && gueltig(Module::Gas) && gasAktuell(t);
      const float g = grenze + (bisher != Stufe::Keine ? 2.0F : 0.0F);
      if (e.daten && t.gasPercent <= g) e.stufe = Stufe::Warnung;
      return e;
    }
    case Id::GasSensorBatterie: {
      Eingang e = eingang(kMin, kMin, kMin, kMin);
      int grenze = 0, batt = 0;
      deviceLoadGasWarn(grenze, batt);
      const uint8_t q = gasQuelle(t);
      e.vorhanden = eingeschaltet(Module::Gas) && (q == GAS_SRC_MOPEKA || q == GAS_SRC_SENSO4S) && batt > 0;
      const int pct = gasBatteriePct(t, q);
      const bool leer = q == GAS_SRC_SENSO4S && t.gasReportKnown && (t.gasFlags & GAS_FLAG_SEEN) && t.gasQuality == 2;
      e.daten = (pct >= 0 || leer) && gasAktuell(t);
      if (e.daten && (leer || (pct >= 0 && pct <= batt))) e.stufe = Stufe::Hinweis;
      return e;
    }
    case Id::BatterieReserve: {
      Eingang e = warnregel::batterieReserve(
          gueltig(Module::Bms) && t.batteryV > 1.0F ? t.batterySoc : NAN, t.batteryA,
          static_cast<float>(deviceBatteryReservePct()), bisher);
      e.vorhanden = eingeschaltet(Module::Bms) && deviceBatteryReservePct() > 0;
      return e;
    }
    case Id::LadegeraetLaedtNicht:
    case Id::LadeplugOffline: {
      const ladest::Status l = ladest::status();
      const bool bereit = l.eingerichtet && l.bestaetigt;
      // Kein Landstrom: laut Zaehler, oder der Nutzer steht autark.
      const bool ohneStrom = g_einst.autark || (t.shoreConfigured && !t.shoreOnline);
      if (id == Id::LadegeraetLaedtNicht)
        return warnregel::ladenLaedtNicht(bereit, l.online, l.befund == lade::Befund::LaedtNicht, !l.online && ohneStrom);
      return warnregel::ladeplugOffline(bereit && l.profil != lade::Profil::Aus, l.online, ohneStrom);
    }
    case Id::SensorOffline: {
      Eingang e = eingang(30 * kSek, 30 * kSek, 30 * kSek, 5 * kSek);
      e.daten = true;
      if (g_status.link == LinkState::Offline) e.stufe = Stufe::Warnung;
      return e;
    }
    default: break;
  }
  if (id >= Id::ModulInnen && id <= Id::ModulGas) {   // Zustand eines Moduls aus der Statusliste
    const Module m = static_cast<Module>(static_cast<int>(id) - static_cast<int>(Id::ModulInnen));
    const ModuleStatus& s = g_status.modules[static_cast<int>(m)];
    Eingang e = eingang(kMin, kMin, kMin, 15 * kSek);
    e.vorhanden = s.state != ModState::Disabled && s.state != ModState::Init;
    // Fehlt die ganze Sensor-Box, meldet das "sensor_offline" - nicht zusaetzlich jedes Modul.
    const bool amSensor = m != Module::Shore && !(m == Module::Inside && t.innenModus == 2);
    e.daten = !(amSensor && g_status.link == LinkState::Offline);
    if (s.severity >= Severity::Warning) e.stufe = Stufe::Warnung;
    return e;
  }
  return Eingang();
}

const char* stufeName(Stufe s) {
  return s == Stufe::Alarm ? "alarm" : s == Stufe::Warnung ? "warning" : s == Stufe::Hinweis ? "hint" : "none";
}

}  // namespace

namespace warnz {

const Einstellungen& einstellungen() { return g_einst; }

bool setzeEinstellungen(const Einstellungen& e) {
  auto imBereich = [](float c) { return isfinite(c) && c >= kFrostMinC && c <= kFrostMaxC; };
  if (!imBereich(e.frostHinweisC) || !imBereich(e.frostWarnungC) || !imBereich(e.frostAlarmC) ||
      e.frostAlarmC > e.frostWarnungC || !warnregel::absicherungGueltig(e.absicherungA))
    return false;
  g_einst = e;
  setzeShellyOptional(e.autark);
  if (g_offen) {   // Preferences schreibt nur geaenderte Werte in den Flash
    g_speicher.putBool("tankAussen", e.tankAussen);
    g_speicher.putFloat("frostH", e.frostHinweisC);
    g_speicher.putFloat("frostW", e.frostWarnungC);
    g_speicher.putFloat("frostA", e.frostAlarmC);
    g_speicher.putInt("absA", e.absicherungA);
    g_speicher.putBool("autark", e.autark);
  }
  return true;
}

float landstromStromA(const Telemetry& t) {
  if (!t.shoreOnline) return NAN;
  return warnregel::landstromA(landstromWerte(t));
}

float landstromFreiW(const Telemetry& t) {
  if (!t.shoreOnline) return NAN;
  return warnregel::freieLeistungW(landstromWerte(t), g_einst.absicherungA);
}

void begin() {
  g_offen = g_speicher.begin("warn", false);
  if (!g_offen) return;
  g_einst.tankAussen = g_speicher.getBool("tankAussen", false);
  g_einst.frostHinweisC = g_speicher.getFloat("frostH", g_einst.frostHinweisC);
  g_einst.frostWarnungC = g_speicher.getFloat("frostW", g_einst.frostWarnungC);
  g_einst.frostAlarmC = g_speicher.getFloat("frostA", g_einst.frostAlarmC);
  g_einst.absicherungA = g_speicher.getInt("absA", g_einst.absicherungA);
  g_einst.autark = g_speicher.getBool("autark", false);
  setzeShellyOptional(g_einst.autark);
  g_listenId = g_speicher.getUInt("lid", 0);
  if (!g_listenId) {
    g_listenId = esp_random() | 1u;
    g_speicher.putUInt("lid", g_listenId);
  }
  g_liste.setzeNaechsteSeq(g_speicher.getUInt("seq", 1));
  if (g_speicher.isKey("merk2")) {
    Satz s[warn::kAnzahl];
    const size_t n = g_speicher.getBytes("merk2", s, sizeof(s)) / sizeof(Satz);
    for (size_t i = 0; i < n; ++i) erinnere(s[i].id, sizeof(s[i].id), s[i].stufe, s[i].quittiert, s[i].seq, s[i].start);
  } else if (g_speicher.isKey("merk")) {
    SatzAlt s[warn::kAnzahl];
    const size_t n = g_speicher.getBytes("merk", s, sizeof(s)) / sizeof(SatzAlt);
    for (size_t i = 0; i < n; ++i) erinnere(s[i].id, sizeof(s[i].id), s[i].stufe, s[i].quittiert, s[i].seq, s[i].start);
  }
}

void tick(const Telemetry& t) {
  const uint32_t jetztMs = millis();
  const time_t jetzt = time(nullptr);
  const uint32_t epoch = jetzt > 1700000000 ? static_cast<uint32_t>(jetzt) : 0;
  g_status = computeSystemStatus(t, deviceModulesMask(), jetztMs);
  // Testmodus: kurze Wartezeiten. Am Ende verschwinden die Meldungen, die erst im Test entstanden.
  static bool imTest = false;
  static bool vorher[warn::kAnzahl];
  const bool test = testmodus::stand().aktiv(jetztMs);
  for (uint8_t i = 0; i < warn::kAnzahl; ++i) {
    const Id id = static_cast<Id>(i);
    if (test && !imTest) vorher[i] = g_liste.zustand(id).aktiv();
    if (!test && imTest && !vorher[i]) g_liste.takt(id, Eingang(), jetztMs, epoch);
    Eingang e = regel(id, t);
    if (test) {
      for (uint32_t& ms : e.anMs) if (ms > 3000) ms = 3000;
      if (e.ausMs > 3000) e.ausMs = 3000;
    }
    g_liste.takt(id, e, jetztMs, epoch);
  }
  imTest = test;
  sichern();
}

const warn::Liste& liste() { return g_liste; }

bool quittiere(Id id) {
  if (!g_liste.quittiere(id)) return false;
  sichern();
  return true;
}

void text(Id id, const Telemetry& t, Text& o) {
  o.titel[0] = o.tat[0] = o.detail[0] = '\0';
  const Stufe s = g_liste.zustand(id).stufe;
  auto setze = [&](const char* titel, const char* tat, const char* detail = "") {
    snprintf(o.titel, sizeof(o.titel), "%s", titel[0] ? tr(titel) : "");
    snprintf(o.tat, sizeof(o.tat), "%s", tat[0] ? tr(tat) : "");
    snprintf(o.detail, sizeof(o.detail), "%s", detail[0] ? tr(detail) : "");
  };
  switch (id) {
    case Id::Frost: {
      const char* rest = "Restwasser in Pumpe und Leitungen gefriert auch bei leerem Tank.";
      if (s == Stufe::Alarm) setze("Frostalarm", "Frostgefahr, Wasser ablassen", rest);
      else if (s == Stufe::Warnung) setze("Frostwarnung", "Heizen oder Wasser ablassen.", rest);
      else setze("Frost drau\xC3\x9F" "en", "Wasser und Leitungen im Blick behalten.", rest);
      if (warnregel::wasserUnbekannt(frostWerte(t)))
        snprintf(o.detail, sizeof(o.detail), "%s %s", tr("Wasserstand unbekannt."), tr(rest));
      break;
    }
    case Id::Landstrom: {
      if (s == Stufe::Alarm) setze("Sicherung kann ausl\xC3\xB6sen", "Sofort Verbraucher ausschalten.");
      else setze("Landstrom stark belastet", "Gro\xC3\x9F" "e Verbraucher ausschalten.");
      const float a = landstromStromA(t);
      if (isfinite(a)) snprintf(o.detail, sizeof(o.detail), tr("%.1f A von %d A"), (double)a, g_einst.absicherungA);
      break;
    }
    case Id::Co2: {
      setze(s >= Stufe::Warnung ? "Jetzt l\xC3\xBC" "ften" : "L\xC3\xBC" "ften empfohlen", "Fenster oder Dachluke \xC3\xB6" "ffnen.");
      if (co2Gueltig(t))
        snprintf(o.detail, sizeof(o.detail), tr("CO2 %u ppm. CO2 ist nicht CO und ersetzt keinen CO-Melder."), static_cast<unsigned>(t.co2Ppm));
      else snprintf(o.detail, sizeof(o.detail), "%s", tr("CO2 ist nicht CO und ersetzt keinen CO-Melder."));
      break;
    }
    case Id::Feuchte: {
      const bool hilft = feuchteLage(t).lueftenHilft;
      setze(s == Stufe::Alarm ? "Kondenswasser" : "Feuchte wird kritisch",
            hilft ? "Kurz und kr\xC3\xA4" "ftig l\xC3\xBC" "ften."
              : co2Gueltig(t) && t.co2Level ? "Wegen CO2 trotzdem l\xC3\xBC" "ften, dabei heizen."
              : "Entfeuchten oder heizen, L\xC3\xBC" "ften hilft nicht.");
      break;
    }
    case Id::GasNiedrig: setze("Gasvorrat niedrig", "Gasflasche bald wechseln."); break;
    case Id::GasSensorBatterie: setze("Gassensor: Batterie schwach", "Batterie des Gassensors wechseln."); break;
    case Id::BatterieReserve: setze("Batterie: Reserve erreicht", "Verbraucher ausschalten oder laden."); break;
    case Id::LadegeraetLaedtNicht: setze("Ladeger\xC3\xA4t l\xC3\xA4" "dt nicht", "Ladeger\xC3\xA4t, Kabel und Sicherung pr\xC3\xBC" "fen."); break;
    case Id::LadeplugOffline: setze("Lade-Plug nicht erreichbar", "Shelly am Ladeger\xC3\xA4t pr\xC3\xBC" "fen."); break;
    case Id::SensorOffline: setze("Keine Verbindung zur Sensor-Box", "Stromversorgung der Sensor-Box pr\xC3\xBC" "fen."); break;
    default:
      if (id >= Id::ModulInnen && id <= Id::ModulGas) {
        const Module m = static_cast<Module>(static_cast<int>(id) - static_cast<int>(Id::ModulInnen));
        setze(moduleName(m), "Sensor und Anschluss pr\xC3\xBC" "fen.");
        snprintf(o.detail, sizeof(o.detail), "%s", tr(g_status.modules[static_cast<int>(m)].message));
      }
      break;
  }
}

const char* kurzname(Id id) {
  switch (id) {
    case Id::Frost: return "Frost";
    case Id::Landstrom: return "Landstrom-Last";
    case Id::Co2: return "CO2";
    case Id::Feuchte: return "Feuchte";
    case Id::GasNiedrig: return "Gasvorrat";
    case Id::GasSensorBatterie: return "Gassensor-Batterie";
    case Id::BatterieReserve: return "Batterie-Reserve";
    case Id::SensorOffline: return "Sensor-Box";
    case Id::LadegeraetLaedtNicht: return "Ladeger\xC3\xA4t";
    case Id::LadeplugOffline: return "Lade-Plug";
    default:
      if (id >= Id::ModulInnen && id <= Id::ModulGas)
        return moduleName(static_cast<Module>(static_cast<int>(id) - static_cast<int>(Id::ModulInnen)));
      return "";
  }
}

uint32_t listenId() { return g_listenId; }

String json(const Telemetry& t) {
  DynamicJsonDocument doc(10240);
  const time_t jetzt = time(nullptr);
  doc["list_id"] = g_listenId;
  doc["now_epoch"] = jetzt > 1700000000 ? static_cast<uint32_t>(jetzt) : 0;
  doc["now_uptime_s"] = millis() / 1000;
  doc["open"] = g_liste.offen();
  doc["highest"] = stufeName(g_liste.hoechsteOffen());
  if (testmodus::stand().aktiv(millis())) doc["test_mode"] = true;
  JsonArray arr = doc.createNestedArray("warnings");
  Id r[warn::kAnzahl];
  const uint8_t n = g_liste.sortiert(r);
  for (uint8_t i = 0; i < n; ++i) {
    const warn::Zustand& z = g_liste.zustand(r[i]);
    Text x;
    text(r[i], t, x);
    JsonObject o = arr.createNestedObject();
    o["id"] = warn::idText(r[i]);
    o["level"] = static_cast<uint8_t>(z.stufe);
    o["level_name"] = stufeName(z.stufe);
    o["title"] = String(x.titel);
    o["action"] = String(x.tat);
    o["detail"] = String(x.detail);
    o["seq"] = z.seq;
    o["start_epoch"] = z.startEpoch;
    o["start_uptime_s"] = z.startUptimeS;
    o["active"] = true;
    o["acknowledged"] = z.quittiert;
    o["no_data"] = z.keineDaten;
  }
  JsonArray ohne = doc.createNestedArray("no_data");
  for (uint8_t i = 0; i < warn::kAnzahl; ++i) {
    const warn::Zustand& z = g_liste.zustand(static_cast<Id>(i));
    if (z.vorhanden && z.keineDaten) ohne.add(warn::idText(static_cast<Id>(i)));
  }
  String out;
  serializeJson(doc, out);
  return out;
}

void loeschen() {
  if (g_offen) g_speicher.clear();
}

}  // namespace warnz
