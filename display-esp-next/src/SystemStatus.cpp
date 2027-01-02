#include "SystemStatus.h"

#include <math.h>
#include <string.h>
#include "BleLink.h"   // BLE_ONLINE_* Bitpositionen
#include "PeripheralDiag.h"   // Klartext zum Ursachencode von BMS und Victron
#include "Config.h"    // SHELLY_HOST (Landstrom optional)

namespace {

bool g_shellyOptional = false;

// Hoeheren Schweregrad behalten (Ok < Info < Warning < Error < Critical).
Severity worse(Severity a, Severity b) {
  return static_cast<uint8_t>(a) >= static_cast<uint8_t>(b) ? a : b;
}

// Plausibilitaet der Messwerte. Jede Pruefung liefert den GRUND als statischen Text (nullptr = in
// Ordnung), damit man bei der Fehlersuche sieht, was nicht stimmt. Die Grenzen sind bewusst weit:
// sie fangen nur physikalisch unmoegliche oder eindeutig defekte Werte (DS18B20 -127 degC bei
// Busfehler, Sensor ohne Umrechnung = NaN, Messfehler weit ausserhalb), keine ungewoehnlichen.
// Ein so bewertetes Modul zeigt in der Oberflaeche "--" statt des Werts.
const char* kNoValue = "kein Messwert";

const char* tempIssue(float c) {
  if (isnan(c)) return kNoValue;
  if (c <= -50.0F || c >= 125.0F) return "Temperatur außerhalb -50 bis 125 °C";
  return nullptr;
}

// Innen 1 kommt von einem Chip (BME280/BMP280): Temperatur, Feuchte und Druck gehoeren zusammen.
// 0 gilt bei Feuchte und Druck als "nicht vorhanden" (Telemetrie-Vorgabe), nicht als Messwert.
const char* insideIssue(const Telemetry& t) {
  if (const char* i = tempIssue(t.insideC)) return i;
  if (std::isfinite(t.humidity) && (t.humidity < 0.0F || t.humidity > 100.0F)) return "Luftfeuchte außerhalb 0 bis 100 %";
  if (std::isfinite(t.pressure) && t.pressure != 0.0F && (t.pressure < 300.0F || t.pressure > 1100.0F)) return "Luftdruck außerhalb 300 bis 1100 hPa";
  return nullptr;
}

// Untergrenze des Wassersensors (A02YYUW): darunter liegt seine Totzone. Spiegelt
// sensor-esp config::water::MIN_VALID_MM.
constexpr float kWaterMinValidMm = 30.0F;

const char* waterIssue(const Telemetry& t) {
  if (isnan(t.waterPercent)) return kNoValue;
  if (t.waterPercent < -1.0F || t.waterPercent > 101.0F) return "Füllstand außerhalb 0 bis 100 %";
  if (std::isfinite(t.waterDistanceMm) && t.waterDistanceMm > 3000.0F) return "Abstand über 3000 mm";
  return nullptr;
}

// Der Sensor liefert nur Werte in der Totzone, der Tank gilt als voll (Sensor-Box zeigt dann 100 %
// mit der Rohentfernung unter der Untergrenze). Kein Fehler, aber ein Hinweis fuer die Fehlersuche.
bool waterInDeadZone(const Telemetry& t) {
  return std::isfinite(t.waterPercent) && t.waterPercent >= 99.5F &&
         std::isfinite(t.waterDistanceMm) && t.waterDistanceMm < kWaterMinValidMm;
}

const char* levelIssue(const Telemetry& t) {
  if (isnan(t.rollMm) || isnan(t.pitchMm)) return kNoValue;
  if ((std::isfinite(t.pitchDeg) && fabsf(t.pitchDeg) > 45.0F) || (std::isfinite(t.rollDeg) && fabsf(t.rollDeg) > 45.0F))
    return "Neigung über 45°";
  return nullptr;
}

const char* bmsIssue(const Telemetry& t) {
  if (isnan(t.batteryV)) return kNoValue;
  if (t.batteryV < 10.0F || t.batteryV > 16.0F) return "Spannung außerhalb 10 bis 16 V";
  if (std::isfinite(t.batterySoc) && (t.batterySoc < 0.0F || t.batterySoc > 100.0F)) return "Ladestand außerhalb 0 bis 100 %";
  if (std::isfinite(t.batteryA) && fabsf(t.batteryA) > 500.0F) return "Strom über 500 A";
  return nullptr;
}

const char* solarIssue(const Telemetry& t) {
  if (isnan(t.solarW)) return kNoValue;
  if (t.solarW < 0.0F || t.solarW > 10000.0F) return "Leistung außerhalb 0 bis 10000 W";
  if (std::isfinite(t.solarPvV) && (t.solarPvV < 0.0F || t.solarPvV > 250.0F)) return "Panelspannung außerhalb 0 bis 250 V";
  if (std::isfinite(t.solarBattV) && t.solarBattV > 0.0F && (t.solarBattV < 10.0F || t.solarBattV > 16.0F)) return "Batteriespannung außerhalb 10 bis 16 V";
  return nullptr;
}

const char* shoreIssue(const Telemetry& t) {
  if (std::isfinite(t.shoreW) && (t.shoreW < 0.0F || t.shoreW > 8000.0F)) return "Leistung außerhalb 0 bis 8000 W";
  if (std::isfinite(t.shoreVoltage) && t.shoreVoltage > 1.0F && (t.shoreVoltage < 150.0F || t.shoreVoltage > 280.0F))
    return "Netzspannung außerhalb 150 bis 280 V";
  return nullptr;
}

const char* gasIssue(const Telemetry& t) {
  if (std::isfinite(t.gasPercent) && (t.gasPercent < -5.0F || t.gasPercent > 110.0F)) return "Füllstand außerhalb 0 bis 100 %";
  if (t.gasKgKnown && std::isfinite(t.gasKg) && (t.gasKg < -5.0F || t.gasKg > 60.0F)) return "Gasmenge außerhalb 0 bis 60 kg";
  return nullptr;
}

bool online(const Telemetry& t, uint8_t bit) { return (t.moduleOnline & bit) != 0; }

// Bewertet ein sensorgespeistes Modul anhand Link, Online-Bit und Wert-Gueltigkeit.
ModuleStatus evalSensorModule(Module id, LinkState link, bool bitOnline,
                              const char* issue, bool simulation) {
  ModuleStatus s{id, ModState::Ok, Severity::Ok, "OK"};
  if (link == LinkState::Offline) {
    s.state = ModState::Offline; s.severity = Severity::Warning; s.message = "Sensor-ESP offline";
    return s;
  }
  if (!bitOnline) {
    s.state = ModState::Offline; s.severity = Severity::Warning; s.message = "nicht erreichbar";
    return s;
  }
  if (issue) {
    s.state = ModState::InvalidData; s.severity = Severity::Warning; s.message = issue;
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

// "nicht erreichbar" sagt wenig: nennt der Sensor einen Grund (BMS/Victron), steht er statt dessen da.
void nennGrund(ModuleStatus& s, uint8_t rolle, uint8_t code) {
  if (s.state != ModState::Offline || !s.message || strcmp(s.message, "nicht erreichbar") != 0) return;
  const char* text = peripheralDiagText(rolle, code);
  if (text) s.message = text;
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

void setzeShellyOptional(bool an) { g_shellyOptional = an; }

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
            s = evalSensorModule(id, r.link, online(t, BLE_ONLINE_BME280), insideIssue(t), t.simulation);
            if (t.innenModus == 1 && t.dispInsideOk && s.state != ModState::Ok && s.state != ModState::Stale)
              s = {id, ModState::Ok, Severity::Ok, "OK (Display-Sensor)"};
          }
          break;
        case Module::Outside:
          s = evalSensorModule(id, r.link, online(t, BLE_ONLINE_DS18B20), tempIssue(t.outsideC), t.simulation); break;
        case Module::Awning:
          // Vorzelt teilt sich den DS18B20-Bus -> gleiches Online-Bit.
          s = evalSensorModule(id, r.link, online(t, BLE_ONLINE_DS18B20), tempIssue(t.awningC), t.simulation); break;
        case Module::Water:
          s = evalSensorModule(id, r.link, online(t, BLE_ONLINE_TANK), waterIssue(t), t.simulation);
          if (s.state == ModState::Ok && !t.simulation && waterInDeadZone(t))
            s = {id, ModState::Ok, Severity::Info, "Totzone: Füllstand gilt als voll"};
          break;
        case Module::Level:
          s = evalSensorModule(id, r.link, online(t, BLE_ONLINE_BNO055), levelIssue(t), t.simulation); break;
        case Module::Bms:
          s = evalSensorModule(id, r.link, online(t, BLE_ONLINE_BMS), bmsIssue(t), t.simulation);
          nennGrund(s, BLE_DEV_BMS, t.bmsDiag); break;
        case Module::Victron:
          s = evalSensorModule(id, r.link, online(t, BLE_ONLINE_VICTRON), solarIssue(t), t.simulation);
          nennGrund(s, BLE_DEV_VICTRON, t.solarDiag); break;
        case Module::Shore:
          // Landstrom laeuft ueber Shelly am Display (unabhaengig vom Sensor-Link).
          // Online = beim letzten Poll erreichbar (nicht anhand Leistung>0).
          if (!t.shoreConfigured) {
            s = {id, ModState::Disabled, Severity::Info, "kein Shelly konfiguriert"};
          } else if (t.shoreOnline) {
            const char* why = shoreIssue(t);
            s = why ? ModuleStatus{id, ModState::InvalidData, Severity::Warning, why}
                    : ModuleStatus{id, ModState::Ok, Severity::Ok, "OK"};
          } else {
            s = g_shellyOptional ? ModuleStatus{id, ModState::Offline, Severity::Info, "autarkes Stehen"}
                                 : ModuleStatus{id, ModState::Offline, Severity::Warning, "nicht erreichbar"};
          }
          break;
        case Module::Gas:
          if (t.gasKgKnown || t.gasKnown) {
            const char* why = gasIssue(t);
            s = why ? ModuleStatus{id, ModState::InvalidData, Severity::Warning, why}
                    : ModuleStatus{id, ModState::Ok, Severity::Ok, t.simulation ? "Demo-Daten" : "OK"};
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
