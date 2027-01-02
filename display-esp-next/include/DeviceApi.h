#pragma once

#include <Arduino.h>
#include "Wetter.h"

bool deviceSaveTank(float emptyMm, float fullMm, float capacityL);
bool deviceSaveLevel(float lengthMm, float widthMm);
bool deviceZeroLevel();
// Einbaulage einlernen: Schritt 0 = waagerecht, Schritt 1 = vorn angehoben.
// Anders als der Nullpunkt heilt das auch vertauschte Achsen und falsche
// Vorzeichen - der Nullpunkt zieht nur einen Versatz ab.
bool deviceLearnLevel(uint8_t schritt);
// Beleg: der beim zweiten Schritt gemessene Winkel. 0 = nicht eingelernt.
float deviceLevelLearnDeg();
bool deviceGasTare();                                           // HX711 leer -> Tara speichern
// --- Gas-Quelle: Aus / Waage (HX711) / Mopeka ---------------------------------
uint8_t deviceGasSource();                  // GAS_SRC_OFF / HX711 / MOPEKA / SENSO4S
uint8_t deviceGasReader();                  // 0 = Sensorbox liest Mopeka/Senso4s (Vorgabe), 1 = Display
bool deviceSetGasReader(uint8_t leser);     // persistent; der Sensor wird informiert
bool deviceSetGasSource(uint8_t quelle);    // persistent; "Aus" schaltet das Gas-Modul ab
// Fuellgewicht (kg) sowie Hoehe bei leer/voll (mm); 0/0 = nicht kalibriert.
bool deviceMopekaSave(float fuellKg, float leerMm, float vollMm);
bool deviceMopekaMark(bool voll);           // aktuelle Hoehe als LEER (false) / VOLL (true)
// Eingelernte Hoehen je Flaschengroesse (5 oder 11 kg). true = eingelernt, false = grobe
// Startwerte. Sie stehen in beiden Faellen in leerMm/vollMm.
bool deviceGasProfile(int kg, float& leerMm, float& vollMm);
void deviceGasProfileSet(int kg, float leerMm, float vollMm);
// Senso4s kurz verbinden: Aktion 0 Konfiguration lesen, 1 schreiben (Leergewicht, Gasmenge,
// Nutzungsmodus), 2 Nullabgleich. Das Ergebnis steht spaeter im Gas-Bericht (Telemetry::gasOp).
bool deviceSenso4sAction(uint8_t aktion, float leerKg, float gasKg, uint8_t modus);
// Warnschwellen: Fuellstand und Sensorbatterie, jeweils in Prozent.
void deviceLoadGasWarn(int& fuellstandPct, int& batteriePct);
// Gemessener Tagesverbrauch an Gas (kg/Tag, geglaettet) fuer die Restreichweite; 0 = noch keiner.
float deviceGasRate();
void deviceSetGasRate(float kgProTag);
void deviceSaveGasWarn(int fuellstandPct, int batteriePct);
// Ausrichtung der Anzeige: 0 quer, 1 hochkant (90), 2 quer (180), 3 hochkant (270).
// Aktiv ist die beim Start gelesene; die gespeicherte gilt nach dem naechsten Neustart.
int deviceActiveOrientation();
int deviceSavedOrientation();
void deviceSetOrientation(int ausrichtung);
// Sprache: 0 Deutsch, 1 English, 2 Nederlands (gilt nach dem naechsten Neustart).
int deviceLanguage();
void deviceSetLanguage(int sprache);
// Beschriftung des zweiten Temperaturfuehlers: 0 "Innen 2", 1 "Vorzelt" (gilt nach dem naechsten Neustart).
// Innen 1: 0 = nur Sensor-Box, 1 = Mittelwert mit dem Sensor am Display, 2 = nur Display-Sensor.
int deviceInnenModus();
void deviceSetInnenModus(int modus);
// Merkt sich die zuletzt gewaehlte Variante (1 Mittelwert, 2 nur Display), damit "Sensor ein" sie wiederherstellt.
int deviceInnenVariante();
// Wetter aus dem Luftdruck. Nur aus dem loop()-Task rufen (Verlauf liegt dort im RAM).
struct WetterInfo {
  float   stationHPa = NAN;   // Druck vor Ort (kann fehlen)
  float   meeresHPa = NAN;    // Druck auf Meereshoehe, nur mit gesetzter Hoehe
  int     hoeheM = wetter::kHoeheUnbekannt;   // nicht gesetzt
  uint8_t tendenz = 0;        // wetter::Tendenz
  float   dp3 = NAN;          // hPa je 3 Stunden
  int32_t spanS = 0;          // so weit reicht die Messung zurueck
};
WetterInfo deviceWetter();
int  deviceHoeheM();                 // wetter::kHoeheUnbekannt, wenn nicht gesetzt
bool deviceSetHoeheM(int meter);     // kHoeheUnbekannt loescht; sonst -400 bis 5000
void deviceSetInnenAn(bool an);
int deviceAwningLabel();
void deviceSetAwningLabel(int wahl);
bool deviceGasSetBottle(float bottleTareKg, float capacityKg);  // Flaschen-Leergewicht + Kapazitaet
bool deviceSetDemo(bool enabled);
bool deviceSetEnergyPrice(float pricePerKwh);
int deviceLoadBrightness();
bool deviceLoadNight();
void deviceSaveDisplay(int brightnessPercent, bool night);
void deviceSetBacklight(int percent);   // echtes PWM-Backlight (0..100)
bool deviceSetVictron(const char* keyHex);
bool deviceSetBmsPassword(const char* password);   // 6 Zeichen; leer = Werkspasswort. Der Sensor speichert es selbst.
bool deviceWifiConnect(const char* ssid, const char* password);
void deviceWifiDisconnect();  // gespeichertes externes WLAN entfernen, AP bleibt online
bool deviceStartWifiScan();  // pausiert laufende STA-Wiederverbindungen fuer die Suche

// BLE-Sensor-Kopplung (7d). Die native UI ruft diese Bruecke, damit sie nicht
// direkt NimBLE/SensorLink einbinden muss.
struct DeviceBleFound { String mac; String name; int rssi; bool active; };
size_t deviceBmsReport(char* out, size_t cap);   // letzter BMS-Bericht des Sensors (Fehlersuche), 0 = keiner
void deviceBleScan();                                      // Suche anstossen
bool deviceBleScanBusy();                                  // laeuft ein Scan?
size_t deviceBleResults(DeviceBleFound* out, size_t max);  // Ergebnisse holen
bool deviceSelectSensor(const char* mac);                  // Sensor koppeln (persistent)
String deviceSelectedSensor();                             // gespeicherte Sensor-MAC

// Manuelle BMS/Victron/Mopeka-Geraetesuche am Sensor (role: 0=BMS, 1=Victron, 3=Mopeka).
struct DevicePeripheral { char mac[18]; char name[17]; int rssi; };
void deviceScanPeripheral(uint8_t role);
bool deviceSelectPeripheral(uint8_t role, const char* mac);
void deviceClearPeripheral(uint8_t role);
// Meldet der Sensor dieses Geraet gerade als online? Wird nach der Auswahl
// gebraucht, um die Probeverbindung zu bestaetigen. Die Oberflaeche soll die
// Protokoll-Bitmaske nicht selbst auswerten muessen.
bool devicePeripheralOnline(uint8_t role);
// --- Zuordnung der DS18B20-Temperaturfuehler -------------------------------
// Welcher Fuehler "aussen" und welcher "Vorzelt" ist, haengt an seiner
// ROM-Adresse und nicht an der Reihenfolge am Bus. Der aktuelle Messwert wird
// mitgeliefert: dadurch laesst sich ein Fuehler durch Anfassen erkennen.
struct DeviceRomSensor {
  char  rom[17];      // 16 Hexzeichen plus Abschluss
  float tempC;
  bool  istAussen;    // aktuell als "aussen" zugeordnet
  bool  istVorzelt;
};
void deviceRequestRomList();                 // Liste beim Sensor anfordern
size_t deviceRomResults(DeviceRomSensor* out, size_t max);
bool deviceAssignRom(uint8_t rolle, const char* rom);   // 0 = aussen, 1 = Vorzelt

// --- Gaswaage ---------------------------------------------------------------
// Ablauf: leere Waage tarieren (deviceGasTare), bekanntes Gewicht auflegen,
// dessen Masse hier melden. Daraus ergibt sich der Skalenfaktor.
void deviceGasCalibrate(float referenzKg);
float deviceGasRaw();        // HX711-Rohwert, auch ohne Kalibrierung
// Rohwerte je kg. 0 oder 1 heisst: nicht kalibriert. Damit laesst sich der
// Erfolg der Kalibrierung belegen, statt ihn zu behaupten.
float deviceGasScale();
// Kandidaten der Rolle nach out[]; setzt *scanning + selMac (aktuell gekoppelt, "" = keine).
size_t devicePeripheralResults(uint8_t role, DevicePeripheral* out, size_t max, bool* scanning, char selMac[18]);

// Access-Point-Konfiguration (seit BLE-Link gefahrlos änderbar).
String deviceApSsid();
// Aktuelles AP-Passwort (leer = offener AP). Beim allerersten Start ohne gesetztes
// Passwort und ohne Wert aus Secrets.h wird hier ein Zufallspasswort erzeugt und gespeichert.
String deviceApPassword();
// Leeres/fehlendes Passwort = unveraendert lassen. Ein OFFENER AP entsteht nur
// bei openNetwork=true. Rueckgabe: 0 ok, 1 SSID ungueltig, 2 Passwort ungueltig,
// 3 offener AP verlangt, aber nicht ausdruecklich bestaetigt.
int deviceSetApConfig(const char* ssid, const char* pass, bool passProvided, bool openNetwork);

// Zugriffsschutz der Einstellungen. Wird NUR lokal am Display gesetzt.
// Leeres Passwort schaltet den Schutz ab; sonst 6-32 Zeichen.
bool deviceWebPasswordSet();
bool deviceSetWebPassword(const char* pass);
// Laeuft der eigene Zugangspunkt? Er bleibt aus, solange kein
// Konfigurationspasswort gesetzt ist.
bool deviceApActive();
// Funkupdate nur nach lokaler Freigabe am Touchdisplay (15 Minuten, einmalig).
bool deviceArmFirmwareUpdate();
// SD-Karte neu suchen (Knopf in den Einstellungen). false: Karte schon online oder Display aus.
bool deviceRescanSd();
bool deviceFirmwareUpdateArmed();
// Zustand des Funkupdates fuer die Vollbildanzeige. phase: 0 bereit, 1 Datei kommt,
// 2 geprueft, 3 laeuft, 4 fertig, 5 Fehler. message ist eine Konstante.
struct OtaView {
  uint8_t phase = 0;
  bool armed = false;
  uint32_t armedLeftS = 0;     // Restzeit der Freigabe
  bool sensorTarget = false;   // Ziel ist der Sensor (sonst das Display)
  uint32_t progress = 0, total = 0;
  const char* message = "";
};
OtaView deviceOtaView();
void deviceCancelFirmwareUpdate();   // Freigabe zurueckziehen / Ergebnis quittieren
// Neustart mit Vorlauf anfordern (ausgefuehrt in loop(), damit eine Meldung
// auf dem Display vorher noch zu lesen ist).
void deviceRequestRestart(uint32_t inMs);

// Shelly-Host (Landstrom) zur Laufzeit konfigurierbar (NVS). Leer = kein Shelly.
String deviceShellyHost();
bool deviceSetShellyHost(const char* host);
// Sucht im AP-Subnetz (192.168.4.2..12) nach einem Shelly (/shelly), speichert
// ihn bei Fund und gibt die IP zurueck (leer = nichts gefunden). Blockiert kurz.
String deviceDetectShelly(bool auchFeste = false);   // blockierend - NUR aus dem Hintergrundtask
// Nicht blockierende Schnittstelle fuer UI und Web:
void deviceRequestShellyDetect();
bool deviceShellyDetectBusy();
String deviceShellyDetectResult();

// Verlauf/Historie aus /logs/current.csv (gemeinsam für Web-Endpoint + native Seite).
constexpr int HISTORY_POINTS = 40;
struct HistoryData {
  HistoryData() { for (float& v : pressure) v = NAN; for (float& v : co2) v = NAN; }
  bool available = false;          // SD + Datei vorhanden
  long samples = 0;                // Gesamtzahl gelesener Messpunkte (Tail)
  int count = 0;                   // gefüllte Chart-Punkte (<= HISTORY_POINTS)
  float inside[HISTORY_POINTS]{};
  float awning[HISTORY_POINTS]{};
  float outside[HISTORY_POINTS]{};
  float battery[HISTORY_POINTS]{};
  float solar[HISTORY_POINTS]{};
  float shore[HISTORY_POINTS]{};
  float water[HISTORY_POINTS]{};
  float pressure[HISTORY_POINTS];  // hPa; mit gesetzter Hoehe auf Meereshoehe umgerechnet, sonst vor Ort
  float co2[HISTORY_POINTS];       // ppm, NAN ohne CO2-Sensor
  float co2Min = NAN, co2Max = NAN;
  float insideMin = 0, insideMax = 0, outsideMin = 0, outsideMax = 0;
  float awningMin = 0, awningMax = 0, batteryMin = 0, batteryMax = 0;
  float pressureMin = NAN, pressureMax = NAN;
  bool pressureSeaLevel = false;    // true: Werte sind auf Meereshoehe umgerechnet
  float solarKwh = 0, shoreKwh = 0, waterDelta = 0;
  // Zeitfenster ehrlich ausweisen: die Aggregate decken den GESAMTEN gelesenen
  // Dateiausschnitt ab, das Diagramm nur die letzten HISTORY_POINTS Messungen.
  // Vorher war dieser Unterschied nirgends sichtbar - Diagramm und Kennzahlen
  // sprachen stillschweigend ueber verschiedene Zeitraeume.
  long long windowStartEpoch = 0;   // erste Zeile im Ausschnitt (0 = keine Uhr)
  long long windowEndEpoch = 0;     // letzte Zeile
  long long chartStartEpoch = 0;    // erste Zeile, die noch im Diagramm steckt
  uint32_t gaps = 0;                // Luecken > 5 min zwischen zwei Zeilen
  uint32_t restarts = 0;            // Uptime laeuft rueckwaerts -> Neustart
  bool anyDemo = false;             // enthaelt der Ausschnitt Demo-Daten?
};
// CO2-Sensor der Sensor-Box. false = nicht verbunden oder Sensor-Firmware ohne CO2.
bool deviceCo2Config(bool aus, bool asc);
bool deviceCo2Calibrate(uint16_t ppm);
bool deviceLoadHistory(HistoryData& out);
// Kehrt sofort zurueck (Zwischenspeicher, Berechnung im Hintergrund). Liefert false,
// solange noch nichts vorliegt; dann zeigt deviceHistoryLoading() an, ob es laeuft.
bool deviceLoadHistoryPeriod(HistoryData& out, uint8_t days);
bool deviceHistoryLoading();
uint32_t deviceHistoryVersion();   // aendert sich, sobald neue Verlaufswerte vorliegen

// Auto-Abdunkelung (Zeitfenster, Minuten seit Mitternacht).
bool deviceLoadAutoDimOn();
int deviceLoadAutoDimStart();
int deviceLoadAutoDimEnd();
int deviceLoadAutoDimNightPct();
void deviceSaveAutoDim(bool on, int startMin, int endMin, int nightPct);
// Abdunkeln nach Sonnenstand statt festem Zeitfenster. Der Ort ist ein Index in
// sonnenstand::kOrte, der Vorlauf in Minuten nach Sonnenuntergang beziehungsweise
// vor Sonnenaufgang.
bool deviceLoadDimSun();
int deviceLoadDimOrt();
int deviceLoadDimOffset();
void deviceSaveDimSun(bool sun, int ortIndex, int offsetMin);
// Zaehler, der steigt, sobald Helligkeit oder Abdunkeln von aussen (Weboberflaeche, Handy) geaendert wurden.
// Die Oberflaeche liest daran ab, dass sie ihre Regler neu aus dem Speicher laden muss.
uint32_t deviceDimGeneration();
void deviceDimChanged();

// --- Versionierte Konfiguration + Einrichtungs-Assistent -------------------
// Persistenz liegt in Preferences ("display"). deviceInitConfig() migriert beim
// Boot alte (unversionierte) Installationen sanft: bestehende Einstellungen
// bleiben erhalten, fehlende Felder bekommen sichere Defaults, und bereits
// eingerichtete Geraete werden NICHT in den Wizard gezwungen.
constexpr int DISPLAY_CONFIG_VERSION = 1;
void deviceInitConfig();               // einmalig in setup() aufrufen (idempotent)
int deviceConfigVersion();             // gespeicherte Version (0 = unversioniert/alt)
bool deviceIsSetupComplete();          // First-Boot-Erkennung
void deviceSetSetupComplete(bool done);
int deviceSetupStep();                 // zuletzt erreichter Wizard-Schritt (Fortsetzen)
void deviceSetSetupStep(int step);
uint16_t deviceModulesMask();          // Bitmaske aktiver Module (siehe enum Module)
void deviceSetModulesMask(uint16_t mask);

// --- Systemdiagnose (fuer Status-Center/Diagnoseseite) ---------------------
// Kapselt Werte, die nur main.cpp kennt (Task-Handles, SD-Status), damit die UI
// nicht direkt auf FreeRTOS-/SD-Interna zugreifen muss.
struct DeviceDiag {
  uint32_t heapFree, heapMin, heapLargest;
  uint32_t heapTotal;                        // gesamter interner Heap (Bytes)
  uint32_t psramFree, psramTotal;
  uint32_t loopStackFree, sensorStackFree;  // Stack-Reserve in Bytes
  uint32_t uptimeS;
  int cpuMhz;
  float chipTempC;                           // interne Chip-Temperatur (NAN wenn n/a)
  bool staConnected;
  int staRssi;
  bool sdOnline;
  uint64_t sdFreeMb;
  uint64_t sdTotalMb;                        // Gesamtkapazitaet der SD (MB)
};
void deviceGetDiag(DeviceDiag& out);

// Safe-Mode aktiv? (mehrere schnelle Neustarts -> optionale Module aus)
bool deviceSafeMode();

// Urlaubsmodus: kumulierte Landstrom-Energie seit Reisebeginn. Baseline (kWh bei
// "Neuen Urlaub starten") liegt persistent im NVS; Gesamtkosten = (aktuelle kWh -
// Baseline) * Strompreis.
float deviceTripStartKwh();
void deviceResetTrip();
void deviceStopTrip();
// Werkseinstellungen: loescht den Speicher BEIDER Geraete und startet neu.
// Kehrt nicht zurueck. Nur nach ausdruecklicher Bestaetigung aufrufen.
void deviceFactoryReset();

// Victron-Quellen-Prioritaet (0=Auto, 1=VE.Direct, 2=BLE). Wird an den Sensor
// gesendet (erzwingt dort die Quelle) und persistent gespeichert.
int deviceVictronPrio();
void deviceSetVictronPrio(int prio);

// Batterie-Nennkapazitaet (Ah) als Fallback fuer die Restlaufzeit, falls das BMS
// keine Kapazitaet meldet. Persistent (NVS), Default 100 Ah.
float deviceBatteryCapacityAh();
void deviceSetBatteryCapacityAh(float ah);
// Reserve-Puffer (%) fuer die Restlaufzeit: Entladezeit wird nur bis zu diesem
// Rest-SoC gerechnet (Batterie nicht leerfahren). Persistent, Default 20 %.
int deviceBatteryReservePct();
void deviceSetBatteryReservePct(int pct);
