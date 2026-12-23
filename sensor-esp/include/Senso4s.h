#pragma once

#include <NimBLEDevice.h>
#include "Senso4sDecode.h"

// Senso4s-Gasflaschenwaage. Die Auswertung der Rundrufe und die Telegramme stehen
// in Senso4sDecode.h (auf dem Rechner getestet); hier ist nur die Funkseite.
//
// Lesen ist PASSIV: der Sensor sendet Fuellstand, Batterie und Zustand alle
// 500 ms im Rundruf, der gemeinsame Scan der App reicht jeden Rundruf an
// onAdvertisement() weiter. Es gibt keine Dauerverbindung.
//
// Nur fuer Einrichtung und Nullabgleich verbindet sich der Sensor-ESP kurz, in
// einer eigenen Aufgabe (der Haupttask mit VE.Direct und Telemetrie steht nie).
// Solange er verbunden ist, sendet der Senso4s nicht und die Hersteller-App kann
// nicht verbinden - es geht nur um Sekunden.
class Senso4sClient {
 public:
  // Ergebnis der letzten Verbindungsaktion (steht im Gasbericht, SENSO4S_OP_*).
  struct OpInfo {
    uint8_t last = 0;          // SENSO4S_OP_*
    uint16_t seq = 0;          // zaehlt bei jedem Abschluss hoch
    bool busy = false;
    uint8_t zeroWarn = 0;      // Warnbits aus der Antwort des Nullabgleichs
    bool configKnown = false;
    senso4s::Config config{};  // zuletzt vom Sensor gelesen/geschrieben
  };

  void onAdvertisement(NimBLEAdvertisedDevice* device);   // BLE-Host-Task
  void tick();                                            // Haupttask
  void setTarget(const uint8_t mac[6]);                   // alles 0 = keiner
  bool hasTarget() const;
  bool wantsScan() const { return !suspended_ && hasTarget(); }   // Rundrufe mitlesen
  void setSuspended(bool s) { suspended_ = s; }           // z. B. waehrend des Updates
  senso4s::State::Snapshot snapshot() const;
  OpInfo opInfo() const;

  // Aktionen anfordern (aus dem BLE-Befehl). false = ungueltig oder gerade belegt.
  bool requestWriteConfig(const senso4s::Config& config);
  bool requestReadConfig();
  bool requestZero();
  // Einmalig true, wenn der Sensor eine Konfiguration geliefert hat (fuer den Abgleich mit gasCap).
  bool takeConfigUpdate(senso4s::Config& out);

  // Sieht der Rundruf nach einem Senso4s aus (Dienst 0x7081, Name oder gueltige Herstellerdaten)?
  static bool looksLikeSenso4s(NimBLEAdvertisedDevice* device);

 private:
  enum Op : uint8_t { OpNone = 0, OpWrite = 1, OpRead = 2, OpZero = 3 };
  mutable portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  senso4s::State state_;
  char targetStr_[18] = "";              // "aa:bb:cc:dd:ee:ff", unter mux_
  NimBLEAddress lastAddr_;               // letzter Rundruf des Sensors, samt Adresstyp
  uint32_t lastHeardMs_ = 0;
  bool addrKnown_ = false;
  volatile bool suspended_ = false;
  volatile bool busy_ = false;           // Verbindungsaufgabe laeuft
  Op pendingOp_ = OpNone;
  senso4s::Config pendingConfig_{};
  OpInfo info_{};
  bool configFresh_ = false;

  struct TaskArg;
  static void taskEntry(void* arg);
  uint8_t runOp(Op op, const NimBLEAddress& address, senso4s::Config& config, uint8_t& zeroWarn);
  void finish(uint8_t code, const senso4s::Config* config, uint8_t zeroWarn);
};
