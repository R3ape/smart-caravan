// Hosttest A03: Kopiert die ECHTE Cache-Semantik aus SensorLink/mergeBleTelemetry
// und faehrt sie gegen das ECHTE computeSystemStatus() aus SystemStatus.cpp.
#include <cstdio>
#include "SystemStatus.h"

// --- 1:1 aus SensorLink.cpp/.h uebernommene Cache-Semantik ---
struct FakeLink {
  bool haveTelemetry_ = false;      // GEPATCHT: wird beim Abholen verbraucht
  float cachedBatteryV = 0;
  void onTelemetryNotify(float v) { cachedBatteryV = v; haveTelemetry_ = true; }
  bool copyTelemetry(float& out) {
    const bool have = haveTelemetry_;
    if (have) { out = cachedBatteryV; haveTelemetry_ = false; }
    return have; }
};

int main() {
  FakeLink link;
  Telemetry t;
  uint32_t now = 1000;

  // t=1000 ms: genau EINE echte Notification vom Sensor
  link.onTelemetryNotify(13.4f);

  // sensorTask-Schleife: alle 500 ms copyTelemetry + mergeBleTelemetry
  // (mergeBleTelemetry setzt sensorOnline=true und lastSensorMs=millis())
  auto sensorTaskTick = [&](uint32_t millisNow) {
    float v;
    if (link.copyTelemetry(v)) {          // <- Original: nur haveTelemetry_
      t.sensorOnline = true;
      t.lastSensorMs = millisNow;         // <- Original: main.cpp:83
      t.batteryV = v;
      t.moduleOnline = 0xFF;
    }
  };

  printf("NACH PAKET 3 - Sensor sendet ab t=1000 ms nichts mehr, BLE bleibt verbunden.\n");
  printf("kLinkUnstableMs=%u  kLinkOfflineMs=%u\n\n", kLinkUnstableMs, kLinkOfflineMs);
  printf("%10s | %-8s | %-22s | %s\n", "t [ms]", "Link", "sensor_age_ms", "Batterie-Modul");
  printf("-----------+----------+------------------------+---------------------------\n");

  for (int i = 0; i < 6; ++i) {
    now = 1000 + i * 12000;              // 0 s, 12 s, 24 s ... nach der letzten Notification
    sensorTaskTick(now);                 // laeuft weiter, weil BLE verbunden ist
    SystemStatusReport r = computeSystemStatus(t, 0xFFFF, now);
    const ModuleStatus* bms = nullptr;
    for (uint8_t k = 0; k < r.count; ++k) if (r.modules[k].id == Module::Bms) bms = &r.modules[k];
    printf("%10u | %-8s | %22u | %s / %s\n", now, linkStateName(r.link),
           r.sensorAgeMs, modStateName(bms->state), bms->message);
  }

  printf("\nGegenprobe: identischer Zustand, aber sensorTask laeuft NICHT mehr mit\n");
  printf("(= Empfangszeit nur bei echter Notification gesetzt):\n");
  Telemetry t2; t2.sensorOnline = true; t2.lastSensorMs = 1000; t2.batteryV = 13.4f; t2.moduleOnline = 0xFF;
  for (int i = 0; i < 3; ++i) {
    now = 1000 + i * 12000;
    SystemStatusReport r = computeSystemStatus(t2, 0xFFFF, now);
    printf("%10u | %-8s | %22u\n", now, linkStateName(r.link), r.sensorAgeMs);
  }
  return 0;
}
