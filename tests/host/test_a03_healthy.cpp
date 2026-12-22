// Regression: gesunder Sensor (1 Hz Notify) darf trotz 2-Hz-Polling nie
// "Instabil" werden - und ein kurzer Aussetzer muss sauber erkannt werden.
#include <cstdio>
#include "SystemStatus.h"
struct Link {
  bool have=false; float v=0;
  void notify(float x){ v=x; have=true; }
  bool copy(float& o){ const bool h=have; if(h){o=v;have=false;} return h; }
};
int main(){
  Link link; Telemetry t; int worst=0; bool everUnstable=false, everOffline=false;
  // 60 s Normalbetrieb: Notify alle 1000 ms, sensorTask-Tick alle 500 ms
  for (uint32_t ms=5000; ms<=65000; ms+=500) {
    if (ms % 1000 == 0) link.notify(13.4f);   // Sensor sendet 1 Hz
    float v; if (link.copy(v)) { t.sensorOnline=true; t.lastSensorMs=ms; t.batteryV=v; t.moduleOnline=0xFF; }
    SystemStatusReport r = computeSystemStatus(t, 0xFFFF, ms);
    if (r.link==LinkState::Unstable) everUnstable=true;
    if (r.link==LinkState::Offline)  everOffline=true;
    if ((int)r.sensorAgeMs > worst && r.sensorAgeMs != UINT32_MAX) worst=(int)r.sensorAgeMs;
  }
  printf("Normalbetrieb 60 s (ab BLE-Connect) @1 Hz Notify / 2 Hz Poll:\n");
  printf("  je Instabil : %s   (erwartet nein)\n", everUnstable?"JA":"nein");
  printf("  je Offline  : %s   (erwartet nein)\n", everOffline?"JA":"nein");
  printf("  max. Alter  : %d ms (erwartet < %u)\n", worst, kLinkUnstableMs);

  // Aussetzer ab t=60 s: muss nach kLinkUnstableMs/kLinkOfflineMs greifen
  printf("\nAussetzer ab 65 s:\n");
  const uint32_t marks[] = {67000, 69000, 73000, 77000};
  for (uint32_t ms : marks) {
    float v; if (link.copy(v)) { t.sensorOnline=true; t.lastSensorMs=ms; }
    SystemStatusReport r = computeSystemStatus(t, 0xFFFF, ms);
    printf("  t=%5u ms -> %-8s (Alter %u ms)\n", ms, linkStateName(r.link), r.sensorAgeMs);
  }
  return (!everUnstable && !everOffline && worst < (int)kLinkUnstableMs) ? 0 : 1;
}
