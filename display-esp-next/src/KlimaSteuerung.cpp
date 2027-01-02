#include "KlimaSteuerung.h"

#include <Arduino.h>
#include <Preferences.h>
#include <time.h>

#include "IrSteuerung.h"
#include "SysLog.h"
#include "Warnzentrale.h"

namespace klimast {
namespace {

constexpr uint32_t kTaktMs = 2000;
constexpr uint32_t kOhneWertS = 300;

Preferences g_pref;
klima::Einstellung g_ein;
klima::Zustand g_z;
Status g_status;
uint32_t g_takt = 0, g_ohneWert = 0;
bool g_ausschalten = false;

bool brauchbar(float v) { return std::isfinite(v) && v > -30.0F && v < 60.0F; }

bool sende(klima::Befehl b) {
  if (ir::sende(static_cast<int>(b)) != ir::Senden::Ok) return false;   // Sperre o. ae.: naechster Takt
  g_status.gesendet = b;
  sysLog(LogLevel::Info, "KLIMA", "Befehl %d gesendet", static_cast<int>(b));
  return true;
}

bool laeuftNoch() {
  return g_status.gesendet != klima::Befehl::Nichts && g_status.gesendet != klima::Befehl::Aus;
}

}  // namespace

void begin() {
  if (!g_pref.begin("klima", false)) return;
  g_ein.wunsch = g_pref.getUChar("wunsch", g_ein.wunsch);
  g_ein.heizen = g_pref.getBool("heizen", false);
  g_ein.nachtVon = g_pref.getUChar("von", g_ein.nachtVon);
  g_ein.nachtBis = g_pref.getUChar("bis", g_ein.nachtBis);
  g_ein.nachtStufe = g_pref.getUChar("nstufe", g_ein.nachtStufe);
  g_ein.tagStufe = g_pref.getUChar("tstufe", g_ein.tagStufe);
}

const klima::Einstellung& einstellung() { return g_ein; }

void setze(const klima::Einstellung& e) {
  g_ein = e;
  g_ein.wunsch = constrain(g_ein.wunsch, klima::kWunschMin, klima::kWunschMax);
  g_ein.nachtVon %= 24; g_ein.nachtBis %= 24;
  g_ein.nachtStufe = constrain(g_ein.nachtStufe, 1, 4);
  g_ein.tagStufe = constrain(g_ein.tagStufe, 1, 4);
  g_pref.putUChar("wunsch", g_ein.wunsch); g_pref.putBool("heizen", g_ein.heizen);
  g_pref.putUChar("von", g_ein.nachtVon); g_pref.putUChar("bis", g_ein.nachtBis);
  g_pref.putUChar("nstufe", g_ein.nachtStufe); g_pref.putUChar("tstufe", g_ein.tagStufe);
  g_z.seitStufeS = klima::kStufeMindestS;   // neue Wahl wirkt sofort auf die Stufe
}

uint8_t angelernt() {
  uint8_t m = 0;
  for (int i = 0; i < ir::kVorgaben; ++i) if (ir::belegt(i)) m |= (1u << i);
  return m;
}

void schalte(bool an) {
  if (an == g_status.an) return;
  g_status.an = an;
  if (an) { g_z = klima::Zustand{}; g_status.gesendet = klima::Befehl::Nichts; g_ohneWert = 0; g_ausschalten = false; }
  else if (laeuftNoch()) g_ausschalten = true;
  g_takt = 0;
}

void handbetrieb() {
  g_status.an = false;
  g_status.gesendet = klima::Befehl::Nichts;
  g_ausschalten = false;
}

Status status() { return g_status; }

void tick(const Telemetry& t) {
  const uint32_t jetzt = millis();
  if (g_takt && jetzt - g_takt < kTaktMs) return;
  const uint32_t dt = g_takt ? (jetzt - g_takt) / 1000 : 0;
  g_takt = jetzt;

  // Innen: Mittelwert aus Sensor-Box und Display; faellt einer aus, zaehlt der andere.
  const bool box = !t.simulation && t.sensorOnline && jetzt - t.lastSensorMs < 15000 && brauchbar(t.boxInsideC) && t.boxInsideC != 0.0F;
  const bool disp = t.dispInsideOk && brauchbar(t.dispInsideC);
  g_status.innen = box && disp ? (t.boxInsideC + t.dispInsideC) / 2.0F : box ? t.boxInsideC : disp ? t.dispInsideC : NAN;
  g_status.aussen = (!t.simulation && t.sensorOnline && brauchbar(t.outsideC) && t.outsideC != 0.0F) ? t.outsideC : NAN;
  const time_t uhr = time(nullptr);
  int stunde = -1;
  if (uhr > 1700000000) { struct tm tmv; localtime_r(&uhr, &tmv); stunde = tmv.tm_hour; }
  g_status.nacht = klima::istNacht(g_ein, stunde);

  if (!g_status.an) {
    g_status.lage = Lage::Aus;
    if (g_ausschalten && (sende(klima::Befehl::Aus) || ir::modus() != ir::Modus::Senden)) g_ausschalten = false;
    return;
  }
  if (!ir::genutzt() || ir::modus() != ir::Modus::Senden) { g_status.lage = Lage::KeinSenden; return; }
  klima::Eingang e;
  e.innen = g_status.innen; e.aussen = g_status.aussen; e.stunde = stunde; e.belegt = angelernt();
  if (!klima::hat(e.belegt, klima::Befehl::Aus) || klima::kuehlen(e.belegt, 1) == klima::Befehl::Nichts) {
    g_status.lage = Lage::NichtAngelernt;
    return;
  }
  // Ohne 230 V hoert die Anlage nichts; danach wird der Zustand neu gesendet.
  if (t.shoreConfigured && !t.shoreOnline) {
    g_status.lage = Lage::KeinLandstrom;
    g_status.gesendet = klima::Befehl::Nichts;
    return;
  }
  const klima::Befehl b = klima::entscheide(g_ein, e, g_z, dt);
  if (!std::isfinite(e.innen)) {
    g_status.lage = Lage::KeinWert;
    g_ohneWert += dt;
    if (g_ohneWert >= kOhneWertS && laeuftNoch()) sende(klima::Befehl::Aus);
    return;
  }
  g_ohneWert = 0;
  g_status.lage = Lage::Laeuft;
  // Direkt nach dem Einschalten nicht erst "Aus" senden.
  if (b == klima::Befehl::Nichts || b == g_status.gesendet) return;
  if (b == klima::Befehl::Aus && g_status.gesendet == klima::Befehl::Nichts) return;
  // Kompressor nur anlaufen lassen, wenn am Stellplatz genug frei ist.
  const bool ruht = !laeuftNoch() || g_status.gesendet == klima::Befehl::Lueften;
  const float frei = warnz::landstromFreiW(t);
  if (ruht && b != klima::Befehl::Aus && b != klima::Befehl::Lueften && std::isfinite(frei) && frei < ir::bedarfW()) {
    g_status.lage = Lage::LandstromKnapp;
    return;
  }
  sende(b);
}

void loeschen() {
  handbetrieb();
  g_pref.clear();
  g_ein = klima::Einstellung{};
}

}  // namespace klimast
