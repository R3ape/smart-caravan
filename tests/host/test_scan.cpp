#include <cstdio>
#include <cstring>
#include <cstdint>
// Modul-Bits aus BleLink.h
enum : uint16_t { MOD_BMS = 1<<5, MOD_VICTRON = 1<<6, MOD_GAS = 1<<8 };
enum : uint8_t { GAS_SRC_HX711 = 1, GAS_SRC_MOPEKA = 2, GAS_SRC_SENSO4S = 3 };
static uint32_t g_now = 100000;
static uint32_t millis(){ return g_now; }
namespace config { namespace bms { bool ENABLED = true; }
                   namespace solar { bool BLE_ENABLED = true; } }
// --- JbdBms::wantsScan(), woertlich ---
struct Bms {
  bool suspended_ = false; void* client_ = nullptr;
  char candidateAddress_[18] = ""; 
  struct { const char* s=""; const char* c_str() const {return s;} bool isEmpty() const {return !*s;} } targetAddress_;
  uint32_t connectBlockedUntil_ = 0;
  bool wantsScan() const {
#include "wantsscan.inc"
  }
} bms;
// --- App::passiveScanNeeded(), woertlich ---
struct Vic { struct { unsigned l=0; unsigned length() const {return l;} } a;
             const decltype(a)& address() const { return a; } } vicObj;
static uint16_t modulesMask_ = 0;
static struct { const decltype(vicObj.a)& address() const { return vicObj.a; } } victronBle_;
static Bms& bms_ = bms;
static uint8_t gasSource_ = GAS_SRC_HX711;
static bool gasReaderDisplay_ = false;   // true: das Display liest die Funk-Gassensoren
static struct { bool t = false; bool hasTarget() const { return t; } } mopeka_;
// Senso4s: wantsScan() = gewaehlt UND faellig UND Rundruf noch nicht gehoert.
static struct { bool w = false; bool wantsScan() const { return w; } } senso4s_;
bool passiveScanNeeded() {
#include "scanneed.inc"
}
int main(){
  struct { const char* name; uint16_t maske; bool vicGekoppelt; bool bmsGekoppelt; bool bmsVerbunden; bool soll; } F[] = {
   {"beide aktiv, beide gekoppelt, BMS sucht",  (uint16_t)(MOD_BMS|MOD_VICTRON), true, true, false, true},
   {"beide aktiv, BMS verbunden",               (uint16_t)(MOD_BMS|MOD_VICTRON), true, true, true,  true},
   {"NUR Victron aktiv (BMS aus)",              MOD_VICTRON,                     true, true, false, true},
   {"NUR BMS aktiv, sucht",                     MOD_BMS,                         true, true, false, true},
   {"NUR BMS aktiv, verbunden",                 MOD_BMS,                         true, true, true,  false},
   {"beide deaktiviert",                        0,                               true, true, false, false},
   {"Victron aktiv, aber nicht gekoppelt",      MOD_VICTRON,                     false,false,false, false},
  };
  int fehler=0;
  printf("%-42s %-8s %-8s %s\n","FALL","soll","ist","");
  printf("------------------------------------------ -------- -------- \n");
  for (auto& f : F) {
    modulesMask_ = f.maske;
    vicObj.a.l = f.vicGekoppelt ? 17 : 0;
    bms.targetAddress_.s = f.bmsGekoppelt ? "aa:bb:cc:dd:ee:ff" : "";
    bms.client_ = f.bmsVerbunden ? (void*)1 : nullptr;
    bms.suspended_ = !(f.maske & MOD_BMS);
    bool ist = passiveScanNeeded();
    bool ok = ist==f.soll; if(!ok) ++fehler;
    printf("%-42s %-8s %-8s %s\n", f.name, f.soll?"Scan":"kein", ist?"Scan":"kein", ok?"":"   <<< ABWEICHUNG");
  }
  // Mopeka (Gas-Quelle): gelauscht wird nur, wenn Modul an, Quelle Mopeka UND ein Sensor gewaehlt.
  struct { const char* name; uint16_t maske; uint8_t quelle; bool gewaehlt; bool soll; } M[] = {
   {"Mopeka gewaehlt + Sensor ausgewaehlt",     MOD_GAS,               GAS_SRC_MOPEKA, true,  true},
   {"Mopeka, aber KEIN Sensor ausgewaehlt",     MOD_GAS,               GAS_SRC_MOPEKA, false, false},
   {"Mopeka-Sensor da, Gas-Modul AUS",          0,                     GAS_SRC_MOPEKA, true,  false},
   {"Quelle Waage, Mopeka-Sensor gespeichert",  MOD_GAS,               GAS_SRC_HX711,  true,  false},
   {"Mopeka + BMS verbunden (BMS braucht nichts)", (uint16_t)(MOD_GAS|MOD_BMS), GAS_SRC_MOPEKA, true, true},
   {"Waage + BMS verbunden, kein Victron",      (uint16_t)(MOD_GAS|MOD_BMS), GAS_SRC_HX711, true, false},
   {"Senso4s: Mopeka-Sensor gespeichert, Quelle Senso4s", MOD_GAS,       GAS_SRC_SENSO4S, true, false},
  };
  for (auto& f : M) {
    modulesMask_ = f.maske;
    vicObj.a.l = 0;
    bms.targetAddress_.s = "aa:bb:cc:dd:ee:ff";
    bms.client_ = (void*)1;
    bms.suspended_ = !(f.maske & MOD_BMS);
    gasSource_ = f.quelle;
    gasReaderDisplay_ = false;
    mopeka_.t = f.gewaehlt;
    bool ist = passiveScanNeeded();
    bool ok = ist==f.soll; if(!ok) ++fehler;
    printf("%-42s %-8s %-8s %s\n", f.name, f.soll?"Scan":"kein", ist?"Scan":"kein", ok?"":"   <<< ABWEICHUNG");
  }
  // Liest das DISPLAY die Funk-Gassensoren, hoert die Sensorbox nicht mehr nach ihnen.
  struct { const char* name; uint8_t quelle; bool gewaehlt; bool braucht; bool soll; } D[] = {
   {"Mopeka gewaehlt, Display liest",           GAS_SRC_MOPEKA,  true,  false, false},
   {"Senso4s faellig, Display liest",           GAS_SRC_SENSO4S, false, true,  false},
   {"Waage, Display liest (egal)",              GAS_SRC_HX711,   true,  true,  false},
  };
  for (auto& f : D) {
    modulesMask_ = MOD_GAS;
    vicObj.a.l = 0;
    bms.targetAddress_.s = "aa:bb:cc:dd:ee:ff";
    bms.client_ = (void*)1;
    bms.suspended_ = true;
    gasSource_ = f.quelle;
    gasReaderDisplay_ = true;
    mopeka_.t = f.gewaehlt;
    senso4s_.w = f.braucht;
    bool ist = passiveScanNeeded();
    bool ok = ist==f.soll; if(!ok) ++fehler;
    printf("%-42s %-8s %-8s %s\n", f.name, f.soll?"Scan":"kein", ist?"Scan":"kein", ok?"":"   <<< ABWEICHUNG");
  }
  gasReaderDisplay_ = false;
  // Senso4s: gelauscht wird nur, wenn Modul an, Quelle Senso4s UND der Takt einen Rundruf braucht.
  struct { const char* name; uint16_t maske; uint8_t quelle; bool braucht; bool soll; } S[] = {
   {"Senso4s faellig, Rundruf fehlt",           MOD_GAS,               GAS_SRC_SENSO4S, true,  true},
   {"Senso4s nicht faellig / schon gehoert",    MOD_GAS,               GAS_SRC_SENSO4S, false, false},
   {"Senso4s faellig, Gas-Modul AUS",           0,                     GAS_SRC_SENSO4S, true,  false},
   {"Quelle Waage, Senso4s haette Bedarf",      MOD_GAS,               GAS_SRC_HX711,   true,  false},
   {"Quelle Mopeka, Senso4s haette Bedarf",     MOD_GAS,               GAS_SRC_MOPEKA,  true,  false},
   {"Senso4s faellig + BMS verbunden",          (uint16_t)(MOD_GAS|MOD_BMS), GAS_SRC_SENSO4S, true, true},
  };
  for (auto& f : S) {
    modulesMask_ = f.maske;
    vicObj.a.l = 0;
    bms.targetAddress_.s = "aa:bb:cc:dd:ee:ff";
    bms.client_ = (void*)1;
    bms.suspended_ = !(f.maske & MOD_BMS);
    gasSource_ = f.quelle;
    gasReaderDisplay_ = false;
    mopeka_.t = false;
    senso4s_.w = f.braucht;
    bool ist = passiveScanNeeded();
    bool ok = ist==f.soll; if(!ok) ++fehler;
    printf("%-42s %-8s %-8s %s\n", f.name, f.soll?"Scan":"kein", ist?"Scan":"kein", ok?"":"   <<< ABWEICHUNG");
  }
  printf("\nEntscheidend: Zeile 3 - bei abgeschaltetem BMS wird weiter gescannt,\n"
         "damit Victron seine Advertisements bekommt (Befund A15).\n");
  printf("%s (%d Abweichungen)\n", fehler?"FAIL":"PASS", fehler);
  return fehler?1:0;
}
