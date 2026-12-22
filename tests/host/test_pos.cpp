#include <cstdio>
#include <cstring>
#include <cstdint>
#include "BleLink.h"
struct DevicePeripheral { char mac[18]; char name[24]; int rssi; };
static void macBytesToStr(const uint8_t m[6], char out[18]) {
  bool z=true; for(int i=0;i<6;++i) if(m[i]) z=false;
  if(z){out[0]='\0';return;} snprintf(out,18,"%02x:%02x:%02x:%02x:%02x:%02x",m[0],m[1],m[2],m[3],m[4],m[5]); }
static size_t results(const BleScanReport& r, uint8_t role, DevicePeripheral* out, size_t max) {
  size_t n=0;
  const uint8_t kMaxEntries = sizeof(r.entries)/sizeof(r.entries[0]);
  const uint8_t count = r.count < kMaxEntries ? r.count : kMaxEntries;
  for (uint8_t i=0;i<count && n<max;++i) {
    if (r.entries[i].role != role) continue;
    macBytesToStr(r.entries[i].mac, out[n].mac);
    strncpy(out[n].name, r.entries[i].name, sizeof(out[n].name)-1);
    out[n].name[sizeof(out[n].name)-1]='\0';
    out[n].rssi = r.entries[i].rssi; ++n; }
  return n; }
int main(){
  BleScanReport r{}; r.count=4;
  const char* names[4]={"Wohnwagen","SmartShunt","JBD-BMS","MPPT"};
  const uint8_t roles[4]={BLE_DEV_BMS,BLE_DEV_VICTRON,BLE_DEV_BMS,BLE_DEV_VICTRON};
  for(int i=0;i<4;++i){ r.entries[i].role=roles[i]; r.entries[i].rssi=-50-i;
    r.entries[i].mac[5]=i+1; strncpy(r.entries[i].name,names[i],sizeof(r.entries[i].name)-1); }
  DevicePeripheral out[6];
  size_t nb=results(r,BLE_DEV_BMS,out,6);
  printf("BMS-Rolle: %zu Treffer (erwartet 2)\n",nb);
  for(size_t i=0;i<nb;++i) printf("   %s  %-12s %d dBm\n",out[i].mac,out[i].name,out[i].rssi);
  size_t nv=results(r,BLE_DEV_VICTRON,out,6);
  printf("Victron-Rolle: %zu Treffer (erwartet 2)\n",nv);
  for(size_t i=0;i<nv;++i) printf("   %s  %-12s %d dBm\n",out[i].mac,out[i].name,out[i].rssi);
  return (nb==2 && nv==2)?0:1; }
