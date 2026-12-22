// A07: devicePeripheralResults() begrenzt die Schleife an r.count (uint8_t vom
// Draht), nicht an der Arraygroesse von entries[6].
#include <cstdio>
#include <cstring>
#include <cstdint>
#include "BleLink.h"

struct DevicePeripheral { char mac[18]; char name[24]; int rssi; };
static void macBytesToStr(const uint8_t m[6], char out[18]) {
  bool z = true; for (int i=0;i<6;++i) if (m[i]) z=false;
  if (z) { out[0]='\0'; return; }
  snprintf(out,18,"%02x:%02x:%02x:%02x:%02x:%02x",m[0],m[1],m[2],m[3],m[4],m[5]);
}

// 1:1 die Schleife aus display-esp-next/src/main.cpp:408 ff.
static size_t devicePeripheralResults(const BleScanReport& r, uint8_t role,
                                      DevicePeripheral* out, size_t max) {
  size_t n = 0;
  const uint8_t kMaxEntries = sizeof(r.entries) / sizeof(r.entries[0]);
  const uint8_t count = r.count < kMaxEntries ? r.count : kMaxEntries;
  for (uint8_t i = 0; i < count && n < max; ++i) {     // <-- GEPATCHT
    if (r.entries[i].role != role) continue;
    macBytesToStr(r.entries[i].mac, out[n].mac);
    strncpy(out[n].name, r.entries[i].name, sizeof(out[n].name) - 1);
    out[n].name[sizeof(out[n].name) - 1] = '\0';
    out[n].rssi = r.entries[i].rssi;
    ++n;
  }
  return n;
}

int main() {
  printf("sizeof(BleScanReport)=%zu  entries[]=%zu Elemente\n",
         sizeof(BleScanReport), sizeof(((BleScanReport*)0)->entries)/sizeof(BleScanEntry));
  BleScanReport r{};                 // exakt sizeof() -> Laengenpruefung im Original greift
  r.version = CARAVAN_BLE_VERSION;
  r.count = 255;                     // <-- einziger manipulierter Wert
  for (int i = 0; i < 6; ++i) { r.entries[i].role = BLE_DEV_BMS; r.entries[i].mac[5] = i+1; }
  DevicePeripheral out[6];
  const size_t n = devicePeripheralResults(r, BLE_DEV_VICTRON, out, 6);  // realer Pfad: beide Rollen werden abgefragt
  printf("gelesen: %zu Eintraege\n", n);
  return 0;
}
