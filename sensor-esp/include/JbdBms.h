#pragma once

#include <NimBLEDevice.h>
#include "Types.h"
#include "JbdAuth.h"

class JbdBms : public NimBLEClientCallbacks {
 public:
  void begin();
  void tick();
  // Der Scan gehoert nicht mehr hierher: App betreibt ihn als gemeinsame
  // Infrastruktur und reicht jedes Advertisement hier herein. Vorher hing der
  // Victron-Empfang am BMS-Ablauf - ein deaktiviertes BMS legte ihn mit still.
  void onAdvertisement(NimBLEAdvertisedDevice* device);
  bool wantsScan() const;   // sucht dieses Modul gerade sein Geraet?
  // Manuelle Kopplung: nur zu dieser gespeicherten MAC verbinden (leer = keine).
  void setTargetAddress(const String& mac);
  const String& targetAddress() const { return targetAddress_; }
  void setSuspended(bool s) { suspended_ = s; }  // waehrend manueller Suche
  // Passwort des BMS (6 Zeichen, Werk 123123). Ungueltig oder leer = Werkspasswort. Aus dem BLE-Task aufrufbar.
  void setPassword(const char* password);
  // Snapshot statt Referenz: receive() laeuft im BLE-Host-Task und schreibt
  // data_/status, waehrend der Haupttask sie fuer die Telemetrie liest. Ohne
  // Schutz konnte ein halb geschriebener Datensatz gelesen werden.
  void snapshot(BatteryData& data, SensorStatus& st) const;
  SensorStatus status;
  // Bericht fuer die Fehlersuche (entsteht, wenn das BMS nach dem Verbinden nicht antwortet). true = neu, einmalig.
  bool takeReport(char* out, size_t cap, size_t& len);
  void onConnect(NimBLEClient* client) override;
  void onDisconnect(NimBLEClient* client) override;

 private:
  NimBLEClient* client_ = nullptr;
  NimBLERemoteCharacteristic* command_ = nullptr;
  NimBLERemoteCharacteristic* notify_ = nullptr;
  // Fester Puffer statt Arduino-String: candidateAddress_ wird aus dem
  // BLE-Host-Task geschrieben und im Haupttask gelesen. Ein String haette dabei
  // Heap-Operationen aus zwei Tasks gleichzeitig ausgeloest.
  mutable portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  char candidateAddress_[18] = "";
  String targetAddress_;              // nur Haupttask (setTargetAddress/tick)
  volatile bool suspended_ = false;   // manuelle Suche aktiv -> nicht auto-scannen
  uint8_t frame_[256]{};
  size_t frameLength_ = 0;
  uint32_t lastActionAt_ = 0, lastPollAt_ = 0;
  bool requestCellsNext_ = false;
  // Reconnect-Bremse: ein erreichbares, aber ungeeignetes Geraet (falsche
  // UUIDs, Subscribe schlaegt fehl) darf keine Dauerschleife ausloesen.
  uint8_t connectFails_ = 0;
  uint32_t connectBlockedUntil_ = 0;
  volatile uint32_t rawNotifies_ = 0;   // Benachrichtigungen seit dem Verbinden, egal welchen Inhalts
  uint32_t writeOks_ = 0, writeFails_ = 0;
  bool securityTried_ = false;
  char report_[480] = ""; size_t reportLen_ = 0; volatile bool reportNew_ = false; bool probed_ = false;
  uint8_t firstRaw_[12]{}; uint8_t firstRawLen_ = 0;
  struct ProbeRx { char uuid[9]; uint8_t len; uint8_t b[10]; };
  ProbeRx probeRx_[6]{}; volatile uint8_t probeRxN_ = 0;
  void runProbe();
  void addReport(const char* fmt, ...);
  static void probeNotify(NimBLERemoteCharacteristic* c, uint8_t* data, size_t length, bool isNotify);
  uint8_t unanswered_ = 0;   // Abfragen seit der letzten gueltigen Antwort (Wahl der Schreibart)
  // Anmeldung: ein neueres JBD-BMS schweigt, bis der App-Schluessel gesendet ist (ggf. samt Passwort).
  enum AuthPhase : uint8_t { AUTH_IDLE, AUTH_APPKEY, AUTH_RANDOM1, AUTH_USERPW, AUTH_RANDOM2, AUTH_ROOTPW, AUTH_DONE };
  enum AuthResult : uint8_t { AUTHRES_NONE, AUTHRES_NO_PASSWORD, AUTHRES_OK, AUTHRES_KEY_REFUSED,
                              AUTHRES_PASSWORD_REFUSED, AUTHRES_ROOT_REFUSED, AUTHRES_NO_REPLY };
  AuthPhase authPhase_ = AUTH_IDLE; AuthResult authResult_ = AUTHRES_NONE;
  uint8_t authRandom_ = 0; uint32_t authSentAt_ = 0;
  volatile bool authRxNew_ = false; jbdauth::Reply authRx_;       // Postfach: Empfang (BLE-Task) -> tick
  char password_[jbdauth::PASSWORD_LEN + 1] = "123123";
  volatile bool authRetryReq_ = false;   // neues Passwort: Anmeldung noch einmal versuchen
  uint8_t authAttempts_ = 0; uint32_t authRetryAt_ = 0;   // bis zu 2 Versuche je Verbindung
  char authTrail_[56] = ""; size_t authTrailLen_ = 0;     // Kennung:Antwort je Schritt, fuer die Fehlersuche
  void startAuth();
  void authStep(uint32_t now);
  void finishAuth(AuthResult result);
  bool sendAuth(const uint8_t* frame, size_t length);
  const char* authText() const;
  BatteryData data_;
  void connectCandidate();
  void noteConnectFailure(const char* grund, uint8_t code);
  bool request(uint8_t command, bool withResponse);   // false = das BMS hat das Schreiben abgelehnt
  void refineDiag();   // aus den Zaehlern den genaueren Grund fuer "keine Antwort" bestimmen
  void receive(const uint8_t* bytes, size_t length);
  void parseFrames();
  void parseFrame(const uint8_t* frame, size_t length);
  static void notifyCallback(NimBLERemoteCharacteristic* characteristic, uint8_t* data, size_t length, bool isNotify);
  static uint16_t be16(const uint8_t* value);
  static int16_t signed16(const uint8_t* value);
  static uint16_t checksum(const uint8_t* data, size_t length);
};
