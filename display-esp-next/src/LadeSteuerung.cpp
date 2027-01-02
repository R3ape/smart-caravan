#include "LadeSteuerung.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_wifi_ap_get_sta_list.h>
#include <time.h>

#include "BleLink.h"
#include "DeviceApi.h"
#include "SysLog.h"

namespace ladest {
namespace {

constexpr uint32_t kAbfrageMs = 5000;
constexpr uint32_t kAusBefristetS = 1800;   // "aus" gilt nur so lange, dann schaltet der Plug selbst ein
constexpr uint32_t kAusErneuernMs = 300000;
constexpr uint32_t kBefundFristMs = 300000;
constexpr int kVollTage = 21;

portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;
Status g_status;
Fund g_funde[kMaxFunde];
int g_anzahlFunde = 0;

Preferences g_pref;
volatile bool g_suchen = false, g_testen = false, g_einrichten = false;
volatile bool g_entfernenAn = false;
char g_entfernenIp[16] = "";

// Nur im Sensor-Task:
lade::Zustand g_zustand;
uint32_t g_regel = 0;             // Kennung der gewaehlten Regel (Profil und Fenster)
uint32_t g_letzterTakt = 0, g_letzteAbfrage = 0, g_letztesAus = 0, g_testEnde = 0;
uint32_t g_befundSeit = 0, g_sekundenSeitVoll = 0, g_gespeichertS = 0, g_letzteIdPruefung = 0, g_letzteNeusuche = 0;
lade::Befund g_rohBefund = lade::Befund::Unbekannt;
bool g_idOk = false;
float g_verbrauchA = NAN;         // gemittelte Entladung waehrend der Pausen
uint32_t g_verbrauchS = 0, g_verbrauchGespeichertS = 0;

Status kopie() { portENTER_CRITICAL(&g_mux); Status s = g_status; portEXIT_CRITICAL(&g_mux); return s; }
template <typename F> void aendere(F f) { portENTER_CRITICAL(&g_mux); f(g_status); portEXIT_CRITICAL(&g_mux); }
void text(char* ziel, size_t n, const char* q) { strncpy(ziel, q ? q : "", n - 1); ziel[n - 1] = '\0'; }

// GET mit kurzen Fristen; liefert den HTTP-Status (<=0 = nicht erreichbar).
// Mit Bluetooth nebenher und sparsam funkenden Shellys dauert der Verbindungsaufbau auch einmal
// deutlich ueber 300 ms - zu knappe Fristen liessen die Suche leer ausgehen.
int hole(const String& url, String* antwort) {
  HTTPClient http;
  http.setConnectTimeout(900);
  http.setTimeout(1500);
  if (!http.begin(url)) return -1;
  const int code = http.GET();
  if (code == 200 && antwort) *antwort = http.getString();
  http.end();
  return code;
}

// Wer antwortet unter dieser Adresse?
bool kennung(const char* ip, Fund& f, bool& passwort) {
  String body;
  if (hole(String("http://") + ip + "/shelly", &body) != 200) return false;
  StaticJsonDocument<768> doc;
  if (deserializeJson(doc, body)) return false;
  const char* id = doc["id"] | "";
  const char* mac = doc["mac"] | "";
  if (!id[0] && !mac[0]) return false;
  f = Fund{};
  text(f.ip, sizeof(f.ip), ip);
  text(f.id, sizeof(f.id), id[0] ? id : mac);
  text(f.typ, sizeof(f.typ), doc["app"] | (doc["type"] | "Shelly"));
  passwort = doc["auth_en"] | false;
  if ((doc["gen"] | 1) >= 2 && !passwort) {
    String st;
    if (hole(String("http://") + ip + "/rpc/Switch.GetStatus?id=0", &st) == 200)
      f.schaltbar = st.indexOf("\"output\"") >= 0 && st.indexOf("\"apower\"") >= 0;
  }
  return true;
}

String basisAdresse() {
  const IPAddress ap = WiFi.softAPIP();
  return String(ap[0]) + "." + ap[1] + "." + ap[2] + ".";
}

// Vergebene Adressen (.2 bis .12) und der Bereich fuer feste Adressen (.200 bis .210).
bool naechsteAdresse(int& i) {
  ++i;
  if (i < 2) i = 2;
  if (i > 12 && i < 200) i = 200;
  return i <= 210;
}

// Die Adressen, die das Display selbst an verbundene Geraete vergeben hat. Letzte Stelle,
// hoechstens max Stueck. Fest eingestellte Adressen stehen hier nicht.
int vergebene(uint8_t* ziel, int max) {
  wifi_sta_list_t liste = {};
  wifi_sta_mac_ip_list_t mitIp = {};
  if (esp_wifi_ap_get_sta_list(&liste) != ESP_OK || esp_wifi_ap_get_sta_list_with_ip(&liste, &mitIp) != ESP_OK) return 0;
  int n = 0;
  for (int i = 0; i < mitIp.num && n < max; ++i) {
    const uint32_t a = mitIp.sta[i].ip.addr;       // Netzwerk-Reihenfolge: letzte Stelle oben
    if (a) ziel[n++] = static_cast<uint8_t>(a >> 24);
  }
  return n;
}

uint8_t g_vorrang[8];
int g_vorrangN = 0, g_vorrangI = 0;

// Suche in Schritten: eine Adresse je Takt, damit der Sensor-Task nie lange steht.
Fund g_neu[kMaxFunde];
int g_neuN = 0, g_pos = 0;          // g_pos = 0: keine Suche laeuft
bool g_nurKennung = false;          // true: nur den bekannten Plug wiederfinden

void sucheSchritt(Status& s) {
  // Zuerst die verbundenen Geraete, dann die beiden Adressbereiche (ohne Doppelte).
  int adresse = 0;
  if (g_vorrangI < g_vorrangN) {
    adresse = g_vorrang[g_vorrangI++];
  } else {
    bool weiter = naechsteAdresse(g_pos);
    for (bool doppelt = true; weiter && doppelt;) {
      doppelt = false;
      for (int i = 0; i < g_vorrangN; ++i) if (g_vorrang[i] == g_pos) doppelt = true;
      if (doppelt) weiter = naechsteAdresse(g_pos);
    }
    if (weiter) adresse = g_pos;
  }
  if (adresse) {
    const String ip = basisAdresse() + adresse;
    Fund f; bool pw = false;
    if (kennung(ip.c_str(), f, pw)) {
      if (g_nurKennung) {
        if (strcmp(f.id, s.id) == 0) {
          text(s.ip, sizeof(s.ip), ip.c_str());
          g_pref.putString("ip", s.ip);
          s.falschesGeraet = false;
          sysLog(LogLevel::Info, "LADEN", "Ladegeraet-Plug unter neuer Adresse %s", s.ip);
          g_pos = 0;
        }
        return;
      }
      f.istLandstrom = deviceShellyHost() == ip;
      if (g_neuN < kMaxFunde) g_neu[g_neuN++] = f;
    }
    return;
  }
  g_pos = 0;
  if (g_nurKennung) return;
  portENTER_CRITICAL(&g_mux);
  memcpy(g_funde, g_neu, sizeof(Fund) * g_neuN);
  g_anzahlFunde = g_neuN;
  g_status.sucht = false;
  portEXIT_CRITICAL(&g_mux);
}

bool schalte(const char* ip, bool an) {
  String url = String("http://") + ip + "/rpc/Switch.Set?id=0&on=" + (an ? "true" : "false");
  if (!an) url += String("&toggle_after=") + kAusBefristetS;
  return hole(url, nullptr) == 200;
}

// Nach einem Stromausfall an, keine eigenen Zeitschaltungen des Plugs.
void richtePlugEin(const char* ip) {
  hole(String("http://") + ip +
       "/rpc/Switch.SetConfig?id=0&config=%7B%22initial_state%22%3A%22on%22%2C%22auto_on%22%3Afalse%2C%22auto_off%22%3Afalse%7D",
       nullptr);
}

// Liest Zustand und Leistung. Prueft regelmaessig, ob dort noch derselbe Plug sitzt.
void frageAb(Status& s, uint32_t jetzt) {
  if (!g_idOk || jetzt - g_letzteIdPruefung > 60000) {
    Fund f; bool pw = false;
    if (!kennung(s.ip, f, pw)) { s.online = false; g_idOk = false; return; }
    g_letzteIdPruefung = jetzt;
    s.passwort = pw;
    s.falschesGeraet = strcmp(f.id, s.id) != 0;
    g_idOk = !s.falschesGeraet && !pw;
    if (!g_idOk) { s.online = false; return; }
  }
  String body;
  StaticJsonDocument<768> doc;
  if (hole(String("http://") + s.ip + "/rpc/Switch.GetStatus?id=0", &body) != 200 || deserializeJson(doc, body) ||
      !doc.containsKey("output")) {
    s.online = false; g_idOk = false; return;
  }
  s.online = true;
  s.plugAn = doc["output"] | false;
  s.watt = doc["apower"] | 0.0F;
}

}  // namespace

void begin() {
  g_pref.begin("lade", false);
  Status s;
  text(s.ip, sizeof(s.ip), g_pref.getString("ip", "").c_str());
  text(s.id, sizeof(s.id), g_pref.getString("id", "").c_str());
  text(s.typ, sizeof(s.typ), g_pref.getString("typ", "").c_str());
  s.eingerichtet = s.ip[0] && s.id[0];
  s.bestaetigt = s.eingerichtet && g_pref.getBool("ok", false);
  s.profil = static_cast<lade::Profil>(g_pref.getUChar("profil", 0));
  if (!s.bestaetigt || s.profil > lade::Profil::Eigenes) s.profil = lade::Profil::Aus;
  s.eigenMin = g_pref.getUChar("min", 30);
  s.eigenMax = g_pref.getUChar("max", 100);
  s.vollAuto = g_pref.getBool("vollAuto", true);
  s.vollJetzt = g_pref.getBool("vollJetzt", false);
  s.maxW = g_pref.getFloat("maxW", 0);
  s.abfahrt = g_pref.getUInt("abf", 0);
  s.abfahrtZiel = g_pref.getUChar("abfZiel", 90);
  g_sekundenSeitVoll = g_gespeichertS = g_pref.getUInt("seitVoll", 0);
  g_zustand.aufwaerts = g_pref.getBool("auf", false);
  g_verbrauchA = g_pref.getFloat("verbr", NAN);
  if (std::isfinite(g_verbrauchA)) g_verbrauchS = 300;   // gespeicherter Wert gilt sofort
  aendere([&](Status& z) { z = s; });
}

void tick(const Telemetry& t) {
  const uint32_t jetzt = millis();
  if (g_entfernenAn) {
    g_entfernenAn = false;
    schalte(g_entfernenIp, true);
  }
  if (g_suchen) { g_suchen = false; g_nurKennung = false; g_neuN = 0; g_pos = 1; g_vorrangN = vergebene(g_vorrang, 8); g_vorrangI = 0; }

  // Laufzeit seit der letzten Vollladung (ohne Uhr: gezaehlte Sekunden).
  const uint32_t dt = g_letzterTakt ? (jetzt - g_letzterTakt) / 1000 : 0;
  if (dt) g_letzterTakt += dt * 1000;
  if (!g_letzterTakt) g_letzterTakt = jetzt;

  Status s = kopie();
  const bool bms = !t.simulation && t.sensorOnline && (t.moduleOnline & BLE_ONLINE_BMS) &&
                   jetzt - t.lastSensorMs < 15000 && t.batteryV > 5.0F && t.batterySoc >= 0 && t.batterySoc <= 100;
  s.bmsGueltig = bms;
  s.soc = bms ? t.batterySoc : NAN;
  g_sekundenSeitVoll += dt;
  if (bms && t.batterySoc >= 99.5F && t.batteryV >= 13.4F) g_sekundenSeitVoll = 0;
  if (g_sekundenSeitVoll < g_gespeichertS || g_sekundenSeitVoll - g_gespeichertS >= 3600) {
    g_gespeichertS = g_sekundenSeitVoll;
    g_pref.putUInt("seitVoll", g_sekundenSeitVoll);
  }
  s.tageSeitVoll = static_cast<uint16_t>(g_sekundenSeitVoll / 86400);

  if (!s.eingerichtet) {
    g_zustand = lade::Zustand{};
    g_regel = 0;
    g_idOk = false;
    aendere([&](Status& z) { z.bmsGueltig = s.bmsGueltig; z.soc = s.soc; z.tageSeitVoll = s.tageSeitVoll; });
    if (g_pos) sucheSchritt(s);
    return;
  }
  if (g_einrichten) { g_einrichten = false; g_idOk = false; richtePlugEin(s.ip); }

  const bool faellig = !g_letzteAbfrage || jetzt - g_letzteAbfrage >= kAbfrageMs;
  if (faellig) {
    g_letzteAbfrage = jetzt;
    frageAb(s, jetzt);
    if (!s.online && !g_pos && jetzt - g_letzteNeusuche > 300000) { g_letzteNeusuche = jetzt; g_nurKennung = true; g_pos = 1; g_vorrangN = vergebene(g_vorrang, 8); g_vorrangI = 0; }
  }
  if (g_pos) sucheSchritt(s);

  lade::Eingang e;
  e.profil = s.profil;
  e.eigenes = {s.eigenMin, s.eigenMax};
  e.datenGueltig = bms;
  e.soc = t.batterySoc; e.spannung = t.batteryV; e.zelleMin = t.cellMin;
  e.solarW = (t.moduleOnline & BLE_ONLINE_VICTRON) ? t.solarW : 0;
  e.vollJetzt = s.vollJetzt;
  e.vollTage = s.vollAuto ? kVollTage : 0;
  e.tageSeitVoll = s.tageSeitVoll;
  // Manche BMS melden ohne Fuehler genau 0 - das ist dann kein Messwert.
  if (bms && t.batteryTemp != 0.0F && t.batteryTemp > -40.0F && t.batteryTemp < 90.0F) e.tempC = t.batteryTemp;
  const time_t uhr = time(nullptr);
  if (s.abfahrt && uhr > 1700000000) {
    e.stundenBisAbfahrt = (static_cast<float>(static_cast<int64_t>(s.abfahrt) - static_cast<int64_t>(uhr))) / 3600.0F;
    if (e.stundenBisAbfahrt <= -lade::kAbfahrtNachlaufH) { setzeAbfahrt(0, s.abfahrtZiel); s.abfahrt = 0; }
    else e.abfahrt = true;
  }
  e.abfahrtZiel = s.abfahrtZiel;
  e.kapazitaetAh = t.batteryFullAh;
  // Ladestrom aus der hoechsten je gemessenen Leistung am Plug; vorsichtig, solange keine bekannt ist.
  e.ladeA = s.maxW > 20.0F ? s.maxW * 0.85F / 13.8F : 5.0F;
  // Neue Wahl des Nutzers wirkt sofort, ohne den Mindestabstand abzuwarten.
  const uint32_t regel = (static_cast<uint32_t>(s.profil) << 16) | (s.eigenMin << 8) | s.eigenMax;
  if (g_regel && regel != g_regel) { g_zustand.seitSchaltenS = lade::kMindestSchaltS; g_zustand.aufwaerts = false; }
  g_regel = regel;
  const bool warAufwaerts = g_zustand.aufwaerts;
  const lade::Ausgang a = lade::entscheide(e, g_zustand, dt);
  // Ein angefangener Ladezyklus ueberlebt den Neustart des Displays.
  if (g_zustand.aufwaerts != warAufwaerts) g_pref.putBool("auf", g_zustand.aufwaerts);
  if (a.vollErreicht) {
    s.vollJetzt = false;
    g_sekundenSeitVoll = g_gespeichertS = 0;
    g_pref.putBool("vollJetzt", false);
    g_pref.putUInt("seitVoll", 0);
    sysLog(LogLevel::Info, "LADEN", "Vollladung abgeschlossen");
  }
  if (a.laden != s.sollAn)
    sysLog(LogLevel::Info, "LADEN", "Ladegeraet %s (Grund %u, %.0f %%)", a.laden ? "ein" : "aus",
           static_cast<unsigned>(a.grund), static_cast<double>(s.soc));
  s.sollAn = a.laden;
  s.grund = a.grund;

  // Verbrauch in den Pausen mitteln (Zeitkonstante eine Stunde) und daraus vorhersagen.
  if (bms && s.online && !s.plugAn && dt && std::isfinite(t.batteryA)) {
    const float last = -t.batteryA;
    if (!std::isfinite(g_verbrauchA)) g_verbrauchA = last;
    else g_verbrauchA += (last - g_verbrauchA) * (dt >= 3600 ? 1.0F : static_cast<float>(dt) / 3600.0F);
    g_verbrauchS += dt;
    if (g_verbrauchS - g_verbrauchGespeichertS >= 1800) {
      g_verbrauchGespeichertS = g_verbrauchS;
      g_pref.putFloat("verbr", g_verbrauchA);
    }
  }
  s.ladenAb = 0;
  if (!a.laden && a.grund != lade::Grund::ZuKalt && bms && uhr > 1700000000) {
    const float h = lade::stundenBisLaden(e, g_verbrauchS >= 300 ? g_verbrauchA : NAN);
    if (std::isfinite(h)) s.ladenAb = static_cast<uint32_t>(uhr) + static_cast<uint32_t>(h * 3600.0F);
  }

  // Schalttest hat Vorrang.
  if (g_testen) {
    g_testen = false;
    if (g_idOk && schalte(s.ip, false)) { g_testEnde = jetzt + 8000; s.testet = true; s.testFertig = false; }
    else s.testet = false;
  }
  if (s.testet) {
    if (static_cast<int32_t>(jetzt - g_testEnde) >= 0 && schalte(s.ip, true)) { s.testet = false; s.testFertig = true; g_letzteAbfrage = 0; }
  } else if (s.online && g_idOk && s.bestaetigt) {
    // Ohne Automatik wird nur wieder eingeschaltet, nie aus.
    const bool soll = s.profil == lade::Profil::Aus ? true : a.laden;
    const bool erneuern = !soll && jetzt - g_letztesAus >= kAusErneuernMs;
    if (faellig && (s.plugAn != soll || erneuern) && (s.profil != lade::Profil::Aus || !s.plugAn)) {
      if (schalte(s.ip, soll)) { s.plugAn = soll; if (!soll) g_letztesAus = jetzt; }
    }
  }

  // Beobachtung: Warnzustaende erst, wenn sie eine Weile anstehen.
  const lade::Befund roh = lade::befunde(s.plugAn, s.online, s.watt, bms, t.batterySoc, t.batteryA);
  if (roh != g_rohBefund) { g_rohBefund = roh; g_befundSeit = jetzt; }
  const bool warnbar = roh == lade::Befund::LaedtNicht || roh == lade::Befund::VerbrauchFrisstAlles;
  s.befund = (warnbar && jetzt - g_befundSeit < kBefundFristMs) ? lade::Befund::Unbekannt : roh;
  if (s.online && s.plugAn && s.watt > s.maxW + 5.0F && s.watt < 3000.0F) { s.maxW = s.watt; g_pref.putFloat("maxW", s.maxW); }

  portENTER_CRITICAL(&g_mux);
  // Nur die Felder des Takts uebernehmen - Bedienung aus dem loop()-Task nicht ueberschreiben.
  if (strcmp(g_status.id, s.id) == 0) {
    memcpy(g_status.ip, s.ip, sizeof(s.ip));
    g_status.online = s.online; g_status.falschesGeraet = s.falschesGeraet; g_status.passwort = s.passwort;
    g_status.plugAn = s.plugAn; g_status.watt = s.watt; g_status.maxW = s.maxW;
    g_status.sollAn = s.sollAn; g_status.grund = s.grund; g_status.befund = s.befund;
    g_status.testet = s.testet; g_status.testFertig = s.testFertig;
    g_status.ladenAb = s.ladenAb;
    if (a.vollErreicht) g_status.vollJetzt = false;
  }
  g_status.bmsGueltig = s.bmsGueltig; g_status.soc = s.soc; g_status.tageSeitVoll = s.tageSeitVoll;
  portEXIT_CRITICAL(&g_mux);
}

Status status() { return kopie(); }

int funde(Fund* ziel, int max) {
  portENTER_CRITICAL(&g_mux);
  const int n = g_anzahlFunde < max ? g_anzahlFunde : max;
  memcpy(ziel, g_funde, sizeof(Fund) * n);
  portEXIT_CRITICAL(&g_mux);
  return n;
}

void sucheAnfordern() {
  aendere([](Status& z) { z.sucht = true; });
  g_suchen = true;
}

bool zuweisen(const char* ip, bool vomLandstrom) {
  Fund f{};
  bool gefunden = false;
  portENTER_CRITICAL(&g_mux);
  for (int i = 0; i < g_anzahlFunde; ++i)
    if (ip && strcmp(g_funde[i].ip, ip) == 0) { f = g_funde[i]; gefunden = true; }
  portEXIT_CRITICAL(&g_mux);
  if (!gefunden || !f.schaltbar) return false;
  // War der Shelly als Landstromzaehler eingetragen (etwa durch die automatische Suche), nur auf
  // ausdrueckliche Bestaetigung uebernehmen. Er ist dann kein Landstromzaehler mehr.
  if (deviceShellyHost() == f.ip) {
    if (!vomLandstrom) return false;
    deviceSetShellyHost("");
  }
  g_pref.putString("ip", f.ip); g_pref.putString("id", f.id); g_pref.putString("typ", f.typ);
  g_pref.putBool("ok", false); g_pref.putUChar("profil", 0); g_pref.putFloat("maxW", 0);
  aendere([&](Status& z) {
    text(z.ip, sizeof(z.ip), f.ip); text(z.id, sizeof(z.id), f.id); text(z.typ, sizeof(z.typ), f.typ);
    z.eingerichtet = true; z.bestaetigt = false; z.profil = lade::Profil::Aus; z.maxW = 0;
    z.online = false; z.testFertig = false;
  });
  g_einrichten = true;
  sysLog(LogLevel::Info, "LADEN", "Ladegeraet-Plug %s zugewiesen", f.ip);
  return true;
}

bool setzeLandstrom(const char* ip) {
  if (!ip || !*ip) return deviceSetShellyHost("");
  if (istLadePlug(ip)) entfernen();
  return deviceSetShellyHost(ip);
}

void entfernen() {
  const Status s = kopie();
  if (s.eingerichtet) { text(g_entfernenIp, sizeof(g_entfernenIp), s.ip); g_entfernenAn = true; }
  for (const char* k : {"ip", "id", "typ", "ok", "profil", "maxW", "vollJetzt", "auf", "abf", "abfZiel"}) g_pref.remove(k);
  aendere([](Status& z) {
    z.eingerichtet = z.bestaetigt = z.online = z.vollJetzt = z.testFertig = false;
    z.ip[0] = z.id[0] = z.typ[0] = '\0';
    z.profil = lade::Profil::Aus; z.maxW = 0; z.abfahrt = 0;
  });
}

bool testStarten() {
  const Status s = kopie();
  if (!s.eingerichtet || !s.online || s.testet) return false;
  g_testen = true;
  aendere([](Status& z) { z.testet = true; z.testFertig = false; });
  return true;
}

bool bestaetigen() {
  if (!kopie().testFertig) return false;
  g_pref.putBool("ok", true);
  aendere([](Status& z) { z.bestaetigt = true; });
  return true;
}

bool setzeProfil(int p) {
  if (p < 0 || p > static_cast<int>(lade::Profil::Eigenes)) return false;
  if (p != 0 && !kopie().bestaetigt) return false;
  g_pref.putUChar("profil", static_cast<uint8_t>(p));
  aendere([p](Status& z) { z.profil = static_cast<lade::Profil>(p); });
  return true;
}

void setzeEigenes(int min, int max) {
  const lade::Fenster f = lade::begrenzt(min, max);
  g_pref.putUChar("min", f.min); g_pref.putUChar("max", f.max);
  aendere([&](Status& z) { z.eigenMin = f.min; z.eigenMax = f.max; });
}

void setzeVollAuto(bool an) {
  g_pref.putBool("vollAuto", an);
  aendere([an](Status& z) { z.vollAuto = an; });
}

void setzeAbfahrt(uint32_t epoche, int ziel) {
  if (ziel < 50) ziel = 50;
  if (ziel > 100) ziel = 100;
  g_pref.putUInt("abf", epoche); g_pref.putUChar("abfZiel", static_cast<uint8_t>(ziel));
  aendere([&](Status& z) { z.abfahrt = epoche; z.abfahrtZiel = static_cast<uint8_t>(ziel); });
}

void setzeVollJetzt(bool an) {
  g_pref.putBool("vollJetzt", an);
  aendere([an](Status& z) { z.vollJetzt = an; });
}

bool istLadePlug(const char* ipOderId) {
  const Status s = kopie();
  return s.eingerichtet && ipOderId && (strcmp(ipOderId, s.ip) == 0 || strstr(ipOderId, s.id) != nullptr);
}

String json() {
  const Status s = kopie();
  Fund f[kMaxFunde];
  const int n = funde(f, kMaxFunde);
  DynamicJsonDocument doc(2048);
  doc["configured"] = s.eingerichtet; doc["confirmed"] = s.bestaetigt;
  doc["host"] = s.ip; doc["id"] = s.id; doc["model"] = s.typ;
  doc["online"] = s.online; doc["wrong_device"] = s.falschesGeraet; doc["auth"] = s.passwort;
  doc["on"] = s.plugAn; doc["wanted_on"] = s.sollAn;
  if (s.online) doc["power"] = s.watt; else doc["power"] = nullptr;
  doc["power_max"] = s.maxW;
  doc["reason"] = static_cast<int>(s.grund); doc["finding"] = static_cast<int>(s.befund);
  doc["bms"] = s.bmsGueltig;
  if (s.bmsGueltig) doc["soc"] = s.soc; else doc["soc"] = nullptr;
  doc["profile"] = static_cast<int>(s.profil); doc["min"] = s.eigenMin; doc["max"] = s.eigenMax;
  doc["full_auto"] = s.vollAuto; doc["full_now"] = s.vollJetzt; doc["days_since_full"] = s.tageSeitVoll;
  doc["departure"] = s.abfahrt; doc["departure_target"] = s.abfahrtZiel;
  doc["charge_expected"] = s.ladenAb;
  doc["searching"] = s.sucht; doc["testing"] = s.testet; doc["test_done"] = s.testFertig;
  JsonArray a = doc.createNestedArray("found");
  for (int i = 0; i < n; ++i) {
    JsonObject o = a.createNestedObject();
    o["host"] = f[i].ip; o["model"] = f[i].typ; o["id"] = f[i].id;
    o["switchable"] = f[i].schaltbar; o["shore"] = f[i].istLandstrom;
  }
  String out; serializeJson(doc, out); return out;
}

void loeschen() { entfernen(); g_pref.clear(); }

}  // namespace ladest
