#include "SystemStatus.h"

#include <math.h>
#include <string.h>
#include "BleLink.h"   // BLE_ONLINE_* Bitpositionen
#include "Config.h"    // SHELLY_HOST (Landstrom optional)

namespace {

// Hoeheren Schweregrad behalten (Ok < Info < Warning < Error < Critical).
Severity worse(Severity a, Severity b) {
  return static_cast<uint8_t>(a) >= static_cast<uint8_t>(b) ? a : b;
}

// Plausibilitaet einer Temperatur. DS18B20 meldet bei Busfehler -127 degC; NaN
// entsteht bei fehlender Umrechnung. Solche Werte duerfen nie als echte
// Messwerte gelten -> InvalidData, UI zeigt "—".
bool tempValid(float c) { return !isnan(c) && c > -50.0F && c < 125.0F; }

bool online(const Telemetry& t, uint8_t bit) { return (t.moduleOnline & bit) != 0; }

// Bewertet ein sensorgespeistes Modul anhand Link, Online-Bit und Wert-Gueltigkeit.
ModuleStatus evalSensorModule(Module id, LinkState link, bool bitOnline,
                              bool valueValid, bool simulation) {
  ModuleStatus s{id, ModState::Ok, Severity::Ok, "OK"};
  if (link == LinkState::Offline) {
    s.state = ModState::Offline; s.severity = Severity::Warning; s.message = "Sensor-ESP offline";
    return s;
  }
  if (!bitOnline) {
    s.state = ModState::Offline; s.severity = Severity::Warning; s.message = "nicht erreichbar";
    return s;
  }
  if (!valueValid) {
    s.state = ModState::InvalidData; s.severity = Severity::Warning; s.message = "unplausibler Messwert";
    return s;
  }
  if (link == LinkState::Unstable) {
    s.state = ModState::Stale; s.severity = Severity::Warning; s.message = "Daten veralten";
    return s;
  }
  s.state = ModState::Ok; s.severity = Severity::Ok;
  s.message = simulation ? "Demo-Daten" : "OK";
  return s;
}

}  // namespace

const char* moduleName(Module m) {
  switch (m) {
    case Module::Inside:  return "Innentemperatur";
    case Module::Outside: return "Au\xC3\x9F""entemperatur";
    case Module::Awning:  return "Vorzelttemperatur";
    case Module::Water:   return "Frischwassertank";
    case Module::Level:   return "Wasserwaage";
    case Module::Bms:     return "JBD-BMS";
    case Module::Victron: return "Victron Solar";
    case Module::Shore:   return "Landstrom";
    case Module::Gas:     return "Gas";
    default:              return "?";
  }
}

const char* modStateName(ModState s) {
  switch (s) {
    case ModState::Disabled:    return "Deaktiviert";
    case ModState::Init:        return "Startet";
    case ModState::Ok:          return "OK";
    case ModState::Stale:       return "Veraltet";
    case ModState::Offline:     return "Offline";
    case ModState::InvalidData: return "Ung\xC3\xBCltig";
    case ModState::Error:       return "Fehler";
    default:                    return "?";
  }
}

const char* severityName(Severity s) {
  switch (s) {
    case Severity::Ok:       return "OK";
    case Severity::Info:     return "Info";
    case Severity::Warning:  return "Warnung";
    case Severity::Error:    return "Fehler";
    case Severity::Critical: return "Kritisch";
    default:                 return "?";
  }
}

const char* linkStateName(LinkState s) {
  switch (s) {
    case LinkState::Online:   return "Online";
    case LinkState::Unstable: return "Instabil";
    case LinkState::Offline:  return "Offline";
    default:                  return "?";
  }
}

SystemStatusReport computeSystemStatus(const Telemetry& t, uint16_t enabledMask, uint32_t nowMs) {
  SystemStatusReport r{};
  r.count = kModuleCount;
  r.simulation = t.simulation;

  // --- Heartbeat/Link zuerst: alle sensorgespeisten Module haengen daran. ---
  const uint32_t age = (t.lastSensorMs == 0) ? UINT32_MAX : (nowMs - t.lastSensorMs);
  r.sensorAgeMs = age;
  if (!t.sensorOnline || age >= kLinkOfflineMs)      r.link = LinkState::Offline;
  else if (age >= kLinkUnstableMs)                    r.link = LinkState::Unstable;
  else                                               r.link = LinkState::Online;

  Severity overall = Severity::Ok;
  for (uint8_t i = 0; i < kModuleCount; ++i) {
    const Module id = static_cast<Module>(i);
    ModuleStatus s{id, ModState::Disabled, Severity::Info, "Deaktiviert"};

    // Mit gewaehltem Display-Sensor zaehlt Innen 1 auch dann, wenn der Schalter fuer den
    // Sensor der Sensor-Box aus ist.
    if (moduleEnabled(enabledMask, id) || (id == Module::Inside && t.innenModus != 0)) {
      switch (id) {
        case Module::Inside:
          if (t.innenModus == 2) {   // nur der Sensor am Display
            s = t.dispInsideOk ? ModuleStatus{id, ModState::Ok, Severity::Ok, "OK (Display-Sensor)"}
                               : ModuleStatus{id, ModState::Offline, Severity::Warning, "Display-Sensor antwortet nicht"};
          } else {
            s = evalSensorModule(id, r.link, online(t, BLE_ONLINE_BME280), tempValid(t.insideC), t.simulation);
            if (t.innenModus == 1 && t.dispInsideOk && s.state != ModState::Ok && s.state != ModState::Stale)
              s = {id, ModState::Ok, Severity::Ok, "OK (Display-Sensor)"};
          }
          break;
        case Module::Outside:
          s = evalSensorModule(id, r.link, online(t, BLE_ONLINE_DS18B20), tempValid(t.outsideC), t.simulation); break;
        case Module::Awning:
          // Vorzelt teilt sich den DS18B20-Bus -> gleiches Online-Bit.
          s = evalSensorModule(id, r.link, online(t, BLE_ONLINE_DS18B20), tempValid(t.awningC), t.simulation); break;
        case Module::Water:
          s = evalSensorModule(id, r.link, online(t, BLE_ONLINE_TANK), !isnan(t.waterPercent), t.simulation); break;
        case Module::Level:
          s = evalSensorModule(id, r.link, online(t, BLE_ONLINE_BNO055), !isnan(t.rollMm) && !isnan(t.pitchMm), t.simulation); break;
        case Module::Bms:
          s = evalSensorModule(id, r.link, online(t, BLE_ONLINE_BMS), !isnan(t.batteryV) && t.batteryV > 5.0F && t.batteryV < 70.0F, t.simulation); break;
        case Module::Victron:
          s = evalSensorModule(id, r.link, online(t, BLE_ONLINE_VICTRON), !isnan(t.solarW), t.simulation); break;
        case Module::Shore:
          // Landstrom laeuft ueber Shelly am Display (unabhaengig vom Sensor-Link).
          // Online = beim letzten Poll erreichbar (nicht anhand Leistung>0).
          if (!t.shoreConfigured) {
            s = {id, ModState::Disabled, Severity::Info, "kein Shelly konfiguriert"};
          } else if (t.shoreOnline) {
            s = {id, ModState::Ok, Severity::Ok, "OK"};
          } else {
            s = {id, ModState::Offline, Severity::Warning, "nicht erreichbar"};
          }
          break;
        case Module::Gas:
          if (t.gasKgKnown || t.gasKnown) {
            s = {id, ModState::Ok, Severity::Ok, t.simulation ? "Demo-Daten" : "OK"};
          } else {
            // Waegezelle optional -> kein Fehler, nur Hinweis.
            // Quelle offen: Waage oder Mopeka noch nicht eingerichtet bzw. ohne Messwert.
            s = {id, ModState::Init, Severity::Info,
                 t.gasReportKnown && t.gasSource == 2 ? "Mopeka ohne Messwert"
                 : t.gasReportKnown && t.gasSource == 3 ? "Senso4s ohne Messwert" : "keine Gasquelle"};
          }
          break;
        default: break;
      }
    }

    r.modules[i] = s;
    overall = worse(overall, s.severity);
  }

  // Ein offliner Sensor-Link ist mindestens eine Warnung, auch wenn einzelne
  // display-seitige Module (Landstrom) noch "OK" melden.
  if (r.link == LinkState::Offline) overall = worse(overall, Severity::Warning);
  r.overall = overall;
  return r;
}
