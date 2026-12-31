#pragma once

// Gemeinsamer BLE-GATT-Vertrag zwischen Sensor-ESP (Server/Peripheral) und
// Display-ESP (Central). Diese Datei MUSS in beiden Projekten identisch sein.
//
// Transport: NimBLE. Ein Service, sechs Charakteristiken. Telemetrie als
// gepackte Binaerstruktur (kein JSON), damit sie in ein Notify-Paket passt.

#include <stdint.h>

#define CARAVAN_BLE_NAME     "CaravanSensor"
#define CARAVAN_BLE_VERSION  11

// Custom 128-bit UUIDs (8-4-4-4-12 Hex).
#define CARAVAN_SVC_UUID          "5ca7ab00-0001-4b00-8b00-000000000001"
#define CARAVAN_CHR_TELEMETRY     "5ca7ab00-0002-4b00-8b00-000000000001"  // NOTIFY + READ
#define CARAVAN_CHR_CALIBRATION   "5ca7ab00-0003-4b00-8b00-000000000001"  // READ + WRITE
#define CARAVAN_CHR_COMMAND       "5ca7ab00-0004-4b00-8b00-000000000001"  // WRITE
#define CARAVAN_CHR_SCAN          "5ca7ab00-0005-4b00-8b00-000000000001"  // READ + NOTIFY (BMS/Victron-Scan)
#define CARAVAN_CHR_OTA_DATA      "5ca7ab00-0006-4b00-8b00-000000000001"  // WRITE + WRITE_NR, ENC
#define CARAVAN_CHR_OTA_STATUS    "5ca7ab00-0007-4b00-8b00-000000000001"  // READ_ENC

// OTA-Datenpaket mit Versatz (Protokoll 10): [5][Versatz u32 LE][Nutzdaten]. Das Display
// sendet in Fenstern ohne Einzelquittung und liest danach den Stand; der Sensor nimmt
// ein Paket nur an, wenn sein Versatz genau dem bisher Empfangenen entspricht. So
// kostet ein verlorenes Paket hoechstens ein Fenster und nie den ganzen Transfer.
// (Operation 3 ohne Versatz bleibt fuer aeltere Stationen im Sensor erhalten.)
#define CARAVAN_OTA_OP_DATA_AT   5
#define CARAVAN_OTA_AT_HEADER    5      // Byte 0 = Operation, 1..4 = Versatz
enum OtaOffsetVerdict : uint8_t {
  OTA_AT_ACCEPT,      // genau das naechste erwartete Paket
  OTA_AT_DUPLICATE,   // schon empfangen (wiederholtes Fenster) - verwerfen
  OTA_AT_GAP,         // davor fehlt etwas - verwerfen, das Display setzt beim Stand neu an
};
inline OtaOffsetVerdict otaOffsetVerdict(uint32_t offset, uint32_t received) {
  return offset == received ? OTA_AT_ACCEPT : (offset < received ? OTA_AT_DUPLICATE : OTA_AT_GAP);
}
// Gas-Bericht (Fassung 9): Quelle, Fuellhoehe, Signal- und Batteriewerte. Eigene
// Charakteristik, weil BleTelemetry mit 180 von 182 Byte voll ist - so bleibt
// die Telemetrie byteweise unveraendert. Ein Display ohne diese Charakteristik
// (aelterer Sensor) laeuft weiter, es fehlen dann nur die Gas-Details.
#define CARAVAN_CHR_GAS           "5ca7ab00-0008-4b00-8b00-000000000001"  // READ_ENC + NOTIFY
// BMS-Bericht (Fehlersuche): Text mit Diensten, Kennlinien und Antworten auf Testabfragen. Fehlt bei aelterem
// Sensor, dann gibt es den Bericht nicht.
#define CARAVAN_CHR_BMSREPORT     "5ca7ab00-0009-4b00-8b00-000000000001"  // READ_ENC + NOTIFY, Text

// CO2-Sensor (SCD41). Eigene Kennlinie, weil BleTelemetry mit 180 von 182 Byte voll ist.
// Rein ergaenzend: CARAVAN_BLE_VERSION bleibt, aeltere Gegenstellen uebersehen sie.
#define CARAVAN_CHR_CO2           "5ca7ab00-000a-4b00-8b00-000000000001"  // READ_ENC + NOTIFY

enum : uint8_t {
  CO2_STATE_MISSING = 0,   // kein Sensor gefunden
  CO2_STATE_STARTING = 1,  // gefunden, noch kein Messwert
  CO2_STATE_READY = 2,
  CO2_STATE_ERROR = 3,     // war da und antwortet nicht mehr
  CO2_STATE_OFF = 4,       // in den Einstellungen abgeschaltet
};
enum : uint8_t {
  CO2_RESULT_NONE = 0,
  CO2_RESULT_OK = 1,
  CO2_RESULT_FAILED = 2,
  CO2_RESULT_TOO_EARLY = 3,  // Kalibrieren erst nach 3 Minuten Messung
  CO2_RESULT_NO_SENSOR = 4,
  CO2_RESULT_BUSY = 5,
};
#pragma pack(push, 1)
struct BleCo2 {
  uint8_t version;
  uint8_t state;     // CO2_STATE_*
  uint16_t ppm;      // nur bei CO2_STATE_READY
  uint16_t ageS;     // Alter der Messung in Sekunden, 0xFFFF = keine
  uint8_t mode;      // 0 = automatisch, 1 = aus
  uint8_t asc;       // automatische Selbstkalibrierung 0/1
  uint8_t lastCmd;   // zuletzt ausgefuehrter CO2-Befehl
  uint8_t result;    // CO2_RESULT_*
  uint8_t seq;       // zaehlt bei jeder Rueckmeldung
  uint16_t runS;     // Messdauer seit dem Start in Sekunden
};
#pragma pack(pop)
static_assert(sizeof(BleCo2) == 13, "BleCo2 muss in jede MTU passen");

// --- Sicherheit: Kopplung ohne Passkey, Bonding, Verschluesselung ------------
// Ohne das hier ist die Verbindung offen: wer in Funkreichweite ist, kann
// Telemetrie mitlesen UND Kommandos schreiben.
//
// Beide Geraete koppeln mit LE Secure Connections und Bonding, aber OHNE
// Passkey ("Just Works"; Protokollfassung 11). Im Quelltext steht deshalb kein
// Geheimnis: der Schluessel wird beim ersten Koppeln per Elliptic-Curve-
// Diffie-Hellman ausgehandelt, danach laeuft alles verschluesselt. Mitlauschen
// bringt nichts. Offen bleibt nur ein AKTIVER Angreifer, der exakt beim ersten
// Koppeln dazwischenfunkt. Dagegen nimmt der Sensor neue Geraete nur an, solange
// er noch nirgends gekoppelt ist oder nach einem Druck auf die BOOT-Taste fuer
// einige Minuten (Kopplungsfenster, sensor-esp/include/PairingPolicy.h). Ein
// bereits gekoppeltes Display wird immer wieder angenommen.
//
// Die Charakteristiken verlangen eine verschluesselte (ENC), keine
// authentifizierte Verbindung. Firmware bleibt zusaetzlich durch die Signatur
// geschuetzt, auch gegen einen Angreifer beim Koppeln.

// Nach so vielen aufeinanderfolgenden Kopplungsfehlern werfen BEIDE Seiten ihre
// gespeicherten Bindungen weg und fangen von vorn an. Das ist die Absicherung
// gegen das Szenario, das uns am meisten Sorge gemacht hat: eine halbseitig
// geloeschte Bindung, bei der sich Display und Sensor dauerhaft aussperren -
// ohne Eingabemoeglichkeit am Sensor und ohne OTA waere das nur noch ueber USB
// zu retten.
#define CARAVAN_BLE_MAX_PAIR_FAILS 3
// --- DS18B20-Zuordnung und Gaswaagen-Kalibrierung (Protokollfassung 4) -------
// Beide Fuehler lassen sich jetzt am Display einrichten, statt ihre Werte im
// Quelltext festzuschreiben.
//
// DS18B20: Welcher Fuehler "aussen" und welcher "Vorzelt" ist, haengt an seiner
// 8 Byte langen ROM-Adresse - NICHT an der Reihenfolge am Bus, die sich beim
// Wiederanlauf aendern kann. Der Sensor meldet die gefundenen Adressen samt
// aktuellem Messwert; am Display waehlt man zu, welche wohin gehoert. Weil die
// Temperatur mitgeliefert wird, genuegt es, einen Fuehler in die Hand zu nehmen
// und zu sehen, welcher Wert steigt.
//
// Die Meldung geht ueber DIESELBE Charakteristik wie die BLE-Geraetesuche. Das
// bisher ungenutzte Feld an vierter Stelle unterscheidet, was drinsteht.
enum : uint8_t {
  SCAN_KIND_BLE     = 0,   // BleScanReport: gefundene BLE-Geraete
  SCAN_KIND_DS18B20 = 1,   // BleRomReport:  gefundene OneWire-Fuehler
};

// Rollen fuer BLE_CMD_SET_DS18B20.
enum : uint8_t {
  DS_ROLE_OUTSIDE = 0,
  DS_ROLE_AWNING  = 1,
};

struct BleRomEntry {
  uint8_t rom[8];    // OneWire-ROM, Byte 0 ist der Familiencode (0x28)
  float   tempC;     // aktueller Messwert, damit sich der Fuehler durch
                     // Anfassen eindeutig zuordnen laesst
};  // 12 Bytes

struct BleRomReport {
  uint8_t version;            // = CARAVAN_BLE_VERSION
  uint8_t scanning;           // immer 0: die Adressen liegen sofort vor
  uint8_t count;              // gefuellte entries
  uint8_t kind;               // = SCAN_KIND_DS18B20
  uint8_t selectedOutside[8]; // aktuell zugeordnet (alles 0 = keine)
  uint8_t selectedAwning[8];
  BleRomEntry entries[6];
};  // 92 Bytes - passt bequem in ein Paket

// Geraeterolle fuer manuelle BLE-Kopplung von BMS/Victron am Sensor-ESP.
enum : uint8_t {
  BLE_DEV_BMS     = 0,
  BLE_DEV_VICTRON = 1,
  BLE_DEV_DS18B20 = 2,   // keine Funksuche - meldet die OneWire-Fuehler
  BLE_DEV_MOPEKA  = 3,   // Mopeka-Pro-Gassensor, nur passiv mitgelesen
  BLE_DEV_SENSO4S = 4,   // Senso4s-Gasflaschenwaage, kurze Verbindung zum Lesen
};

// Gas-Quelle (BLE_CMD_GAS_SOURCE, BleGasReport.source).
enum : uint8_t {
  GAS_SRC_OFF    = 0,
  GAS_SRC_HX711  = 1,   // Gasflaschenwaage
  GAS_SRC_MOPEKA = 2,   // Mopeka Pro, BLE
  GAS_SRC_SENSO4S = 3,  // Senso4s, BLE (Prozentwert vom Sensor selbst)
};

// BleGasReport.flags
enum : uint8_t {
  GAS_FLAG_VALID      = 1 << 0,  // gueltiger, nicht veralteter Fuellstand
  GAS_FLAG_CALIBRATED = 1 << 1,  // leer/voll bzw. Waage kalibriert
  GAS_FLAG_SIMULATION = 1 << 2,  // Simulationsbetrieb (Demo-Modus)
  GAS_FLAG_PAIRED     = 1 << 3,  // Mopeka: ein Sensor ist ausgewaehlt
  GAS_FLAG_SEEN       = 1 << 4,  // Mopeka: seit der Wahl mindestens ein Paket gehoert
};

// Senso4s im BleGasReport (gleiche Groesse, andere Bedeutung der Mopeka-Felder):
//   quality       Status des Rundrufs (senso4s::Status: 0 Ok, 1 Nullabgleich fehlt,
//                 2 Batterie leer, 3 Einrichtungsfehler, 4 Anlaufwarnung, 5 unbekannt)
//   hardwareId    Nutzungsmodus (Bits 0-2, 1..5), Bit 3 = PLUS, Bits 4-6 = Warnbits
//                 (1 Temperatur, 2 Neigung, 4 Bewegung)
//   sensorMilliV  Batterie in PROZENT (0xFFFF = unbekannt)
//   emptyMm       Leergewicht der Flasche in kg, wie im Sensor gespeichert (NAN = unbekannt)
//   fullMm        Gasmenge in kg, wie im Sensor gespeichert (NAN = unbekannt)
//   reserved      Ergebnis der letzten Verbindungsaktion: Bits 0-3 SENSO4S_OP_*,
//                 Bits 4-5 = laufende Nummer (zaehlt je Abschluss, Bit 6 = laeuft gerade,
//                 Bits 4-5 sind nur zum Erkennen "neues Ergebnis")
// Ergebnis einer Aktion (SENSO4S_OP_*), Bits 0-3 von reserved.
enum : uint8_t {
  SENSO4S_OP_NONE           = 0,   // noch nichts versucht
  SENSO4S_OP_OK             = 1,
  SENSO4S_OP_NOT_HEARD      = 2,   // Sensor seit einer Minute nicht gehoert (Reichweite?)
  SENSO4S_OP_BUSY_LINK      = 3,   // kein freier Verbindungsplatz
  SENSO4S_OP_CONNECT_FAILED = 4,   // Verbindung kam nicht zustande (App verbunden?)
  SENSO4S_OP_NO_SERVICE     = 5,   // Dienst fehlt
  SENSO4S_OP_REJECTED       = 6,   // Merkmal fehlt oder der Sensor lehnte ab
  SENSO4S_OP_TIMEOUT        = 7,   // keine Meldung des Nullabgleichs
  SENSO4S_OP_ZERO_WARN      = 8,   // Nullabgleich ohne Erfolg, Warnbits siehe Bericht
  SENSO4S_OP_FAILED         = 9,   // sonstiger Fehler
};
constexpr uint8_t SENSO4S_BUSY_BIT = 1 << 6;

// online-Bits (BleTelemetry.online)
enum : uint8_t {
  BLE_ONLINE_BMS     = 1 << 0,
  BLE_ONLINE_VICTRON = 1 << 1,
  BLE_ONLINE_TANK    = 1 << 2,
  BLE_ONLINE_BNO055  = 1 << 3,
  BLE_ONLINE_BME280  = 1 << 4,
  BLE_ONLINE_DS18B20 = 1 << 5,
};

// flags-Bits (BleTelemetry.flags)
enum : uint8_t {
  BLE_FLAG_SIMULATION      = 1 << 0,
  BLE_FLAG_GAS_KNOWN       = 1 << 1,
  BLE_FLAG_DOOR_OPEN       = 1 << 2,
  BLE_FLAG_DOOR_KNOWN      = 1 << 3,
  BLE_FLAG_BATT_CHARGING   = 1 << 4,
  BLE_FLAG_BATT_DISCHARGING= 1 << 5,
  BLE_FLAG_FILL2_KNOWN     = 1 << 6,  // Reserve: weiterer Fuellstandssensor
  BLE_FLAG_GASKG_KNOWN     = 1 << 7,  // Reserve: Gas-Waegezelle liefert kg
};

// Solar-Ladephase (BleTelemetry.solarState)
enum : uint8_t {
  BLE_SOLAR_OFFLINE = 0,
  BLE_SOLAR_BULK = 1,
  BLE_SOLAR_ABSORPTION = 2,
  BLE_SOLAR_FLOAT = 3,
  BLE_SOLAR_OTHER = 4,
  BLE_SOLAR_STORAGE = 5,
  BLE_SOLAR_EQUALIZE = 6,
  BLE_SOLAR_FAULT = 7,
  BLE_SOLAR_STARTING = 8,
};

#pragma pack(push, 1)
struct BleTelemetry {
  uint8_t version;     // = CARAVAN_BLE_VERSION
  uint8_t flags;       // BLE_FLAG_*
  uint8_t online;      // BLE_ONLINE_*
  uint8_t solarState;  // BLE_SOLAR_*
  // Neigung / Wasserwaage
  float pitchMm, rollMm, rawPitchDeg, rawRollDeg, pitchDeg, rollDeg;
  float vehicleLengthMm, vehicleWidthMm;
  // Klima (BME280 innen liefert auch Feuchte/Druck)
  float insideC, outsideC, awningC, humidity, pressure;
  // Wasser + Reserve fuer weiteren Fuellstandssensor (z.B. Grauwasser)
  float waterLiters, waterPercent, waterDistanceMm, fill2Percent;
  // Batterie (JBD-BMS)
  float batteryV, batterySoc, batteryA, batteryPower, batteryTemp;
  float cellMin, cellMax, cellDiff;
  uint16_t batteryCycles;
  uint8_t cellCount;
  uint8_t bmsDiag;     // BMS_DIAG_*: warum das BMS keine Daten liefert (0 = kein Grund / unbekannt)
  // Solar (Victron)
  float solarW, solarA, solarPvV, solarBattV;
  // Gas: Prozent + Reserve fuer Waegezelle (kg)
  float gasPercent, gasKg;
  // ACHTUNG: reserved0/reserved1 sind trotz des Namens NICHT frei. Sie tragen
  // seit Fassung 3 die Rest- und Gesamtkapazitaet der Batterie (Ah) fuer die
  // Restlaufzeitschaetzung - siehe App.cpp und main.cpp. Der Name bleibt, damit
  // die Reihenfolge der Felder unveraendert bleibt.
  float reserved0;   // = Restkapazitaet in Ah
  float reserved1;   // = Gesamtkapazitaet in Ah
  // HX711-Rohwert. Wird auch ohne Kalibrierung gesendet, damit sich die Waage
  // am Display einrichten laesst, ohne den Serienmonitor anzuschliessen.
  float gasRaw;
  // Rohwerte je Kilogramm. 0 bedeutet "nie kalibriert", 1 ist der alte
  // Platzhalter und zaehlt ebenfalls nicht. Das Display braucht diesen Wert,
  // um die Kalibrierung BELEGEN zu koennen statt sie nur zu behaupten: aus
  // gasKg allein laesst sich das nicht ablesen, denn das wird bei negativem
  // Rest auf 0 begrenzt - eine geglueckte Kalibrierung mit einem Referenz-
  // gewicht unterhalb des Flaschen-Leergewichts saehe dann wie ein Fehlschlag
  // aus.
  float gasScale;
  // Beleg fuer die eingelernte Einbaulage: der beim zweiten Schritt gemessene
  // Winkel in Grad. 0 heisst "nicht eingelernt" - damit kann das Display den
  // Erfolg BELEGEN statt ihn zu behaupten, so wie beim Kalibrierfaktor der
  // Gaswaage.
  float levelLearnDeg;
  float sensorFreeKb;  // freier Heap des Sensor-ESP (KB), Diagnose
  char firmware[12];
  // Status der Einbaulagen-Kalibrierung (Fassung 7). Revision steigt bei jedem
  // verarbeiteten Lernkommando, damit auch ein wiederholter gleicher Wert als
  // neue Antwort erkannt wird. Die Gradwerte erlauben Live-Feedback.
  uint16_t levelLearnRevision;
  uint8_t levelLearnState;  // LEVEL_LEARN_*
  uint8_t solarDiag;   // SOLAR_DIAG_*: warum Victron per BLE keine Daten liefert (0 = kein Grund)
  float levelMotionDeg;
  float levelRequiredDeg;
};  // 180 Bytes, passt bei MTU>=185 (182 Byte ATT-Nutzdaten)
static_assert(sizeof(BleTelemetry) == 180, "BLE-Telemetrie muss in ein Notify passen");

// Ursachen, die der Sensor-ESP fuer BMS und Victron-BLE meldet. Sie belegen sich in
// bmsDiag/solarDiag (frueher ungenutzte Reservebytes, Struktur und Laenge unveraendert):
// ein altes Display ignoriert sie, ein neues Display zeigt bei altem Sensor keinen Grund.
enum BmsDiag : uint8_t {
  BMS_DIAG_NONE = 0,
  BMS_DIAG_NOT_SEEN = 1,       // Adresse bisher nicht im Rundruf gehoert
  BMS_DIAG_CONNECT_FAILED = 2, // Verbindungsaufbau scheiterte (z. B. von einem Handy belegt)
  BMS_DIAG_NO_SERVICE = 3,     // verbunden, aber JBD-Dienst/Kennlinien fehlen oder unbrauchbar
  BMS_DIAG_NO_ANSWER = 4,      // verbunden und abonniert, aber keine Antwort auf die Abfrage
  BMS_DIAG_BAD_FRAME = 5,      // Antwort mit falscher Pruefsumme/Kennung
  BMS_DIAG_DISCONNECTED = 6,   // Verbindung wurde getrennt
  BMS_DIAG_WRITE_REFUSED = 7,  // verbunden, aber das BMS lehnt das Schreiben der Abfrage ab (Passwort/Kopplung?)
  BMS_DIAG_OTHER_DATA = 8,     // verbunden, es kommen Daten, aber nicht im JBD-Format
  BMS_DIAG_PASSWORD_WRONG = 9, // das BMS hat die Anmeldung (Schluessel oder Passwort) abgelehnt
};
enum SolarDiag : uint8_t {
  SOLAR_DIAG_NONE = 0,
  SOLAR_DIAG_KEY_MISSING = 1,
  SOLAR_DIAG_KEY_INVALID = 2,
  SOLAR_DIAG_KEY_MISMATCH = 3,
  SOLAR_DIAG_DECRYPT_FAILED = 4,
  SOLAR_DIAG_NO_VALUES = 5,    // Geraet meldet "nicht verfuegbar"
  SOLAR_DIAG_NOT_SEEN = 6,     // Adresse bisher nicht im Rundruf gehoert
  SOLAR_DIAG_UNSUPPORTED = 7,  // Geraet gehoert, Datensatz aber kein Solarregler-Datensatz
  SOLAR_DIAG_TIMEOUT = 8,      // war da, schweigt seit Minuten
};

struct BleCalibration {
  float tankEmptyMm, tankFullMm, tankCapacityL, vehicleLengthMm, vehicleWidthMm;
};  // 20 Bytes

// Manuelle Geraetesuche (BMS/Victron): Sensor scannt auf Kommando und legt die
// gefundenen Kandidaten hier ab; das Display liest die Charakteristik.
struct BleScanEntry {
  uint8_t mac[6];    // BLE-Adresse
  int8_t  rssi;
  uint8_t role;      // BLE_DEV_BMS / BLE_DEV_VICTRON
  char    name[16];
};  // 24 Bytes
struct BleScanReport {
  uint8_t version;
  uint8_t scanning;          // 1 = Scan laeuft noch
  uint8_t count;             // gefuellte entries
  uint8_t kind;              // SCAN_KIND_BLE - unterscheidet von BleRomReport
  uint8_t selectedBms[6];    // aktuell gekoppelte MAC (00.. = keine)
  uint8_t selectedVictron[6];
  uint8_t selectedGas[6];     // seit Fassung 9: gewaehlter BLE-Gassensor der
                              // gewaehlten Quelle (Mopeka ODER Senso4s)
  BleScanEntry entries[6];
};  // 166 Bytes, passt in ein Paket bei MTU>=185
static_assert(sizeof(BleScanReport) == 166, "Scanbericht muss in ein Notify passen");

// Gas-Bericht, eine Sekunde im Takt der Telemetrie. NAN heisst "unbekannt".
struct BleGasReport {
  uint8_t version;        // = CARAVAN_BLE_VERSION
  uint8_t source;         // GAS_SRC_* - die WIRKSAME Quelle (Aus, wenn Modul aus)
  uint8_t flags;          // GAS_FLAG_*
  uint8_t quality;        // Mopeka-Messqualitaet 0..3
  uint16_t ageS;          // Sekunden seit der letzten guten Messung, 0xFFFF = nie
  int8_t  tempC;          // Mopeka-Temperatur
  int8_t  rssi;           // Mopeka-Empfangsstaerke
  uint16_t sensorMilliV;  // Mopeka-Batterie in mV
  uint8_t hardwareId;     // Mopeka-Hardware-ID (Byte 0 der Rundrufe)
  uint8_t reserved;
  float heightMm;         // Mopeka: Fuellhoehe, gefiltert
  float emptyMm;          // gespeicherte Hoehe bei "leer"
  float fullMm;           // gespeicherte Hoehe bei "voll"
  float percent;          // Fuellstand in %
  float kg;               // Restgas in kg
  float fillKg;           // Fuellgewicht der Flasche in kg (Kapazitaet)
};  // 36 Bytes
static_assert(sizeof(BleGasReport) == 36, "Gas-Bericht: Groesse");
#pragma pack(pop)

// COMMAND-Charakteristik: 1 Byte Opcode + Payload.
enum : uint8_t {
  BLE_CMD_ZERO_LEVEL      = 0x01,  // ohne Payload
  BLE_CMD_SET_DEMO        = 0x02,  // 1 Byte: 0/1
  BLE_CMD_SET_VICTRON_KEY = 0x03,  // bis 32 ASCII-Hex-Zeichen
  BLE_CMD_SCAN_START      = 0x04,  // 1 Byte: role -> Sensor scannt ~8s nach BMS/Victron
  BLE_CMD_SELECT_DEVICE   = 0x05,  // 7 Byte: role + mac[6] -> speichern + verbinden
  BLE_CMD_CLEAR_DEVICE    = 0x06,  // 1 Byte: role -> gespeichertes Geraet loeschen
  BLE_CMD_GAS_TARE        = 0x07,  // ohne Payload -> HX711-Rohwert als Leer-Tara speichern
  BLE_CMD_GAS_SET_BOTTLE  = 0x08,  // 8 Byte: float Flaschen-Leergewicht(kg) + float Kapazitaet(kg)
  BLE_CMD_SET_MODULES     = 0x09,  // 2 Byte: uint16 Aktiv-Maske (MOD_*) -> deaktivierte Sensoren aus
  BLE_CMD_SET_VICTRON_PRIO= 0x0A,  // 1 Byte: VICTRON_PRIO_* (Quelle BLE/VE.Direct erzwingen)
  // Werkseinstellungen: loescht den kompletten NVS-Bereich des Sensors
  // (Kalibrierungen, gekoppelte BMS-/Victron-Geraete, Modulmaske, Demo-Modus)
  // samt BLE-Bindungen und startet neu. Ohne Nutzdaten - versehentlich
  // ausloesbar soll das nicht sein, deshalb fragt das Display vorher nach.
  BLE_CMD_FACTORY_RESET   = 0x0B,  // ohne Payload
  BLE_CMD_SET_DS18B20     = 0x0C,  // 9 Byte: rolle (DS_ROLE_*) + rom[8]
  BLE_CMD_LEVEL_LEARN     = 0x0E,  // 1 Byte: 0 = Referenz, 1 = vorn angehoben,
                                   // 2..7 = manuell +X/-X/+Y/-Y/+Z/-Z,
                                   // 8 = beide Richtungen umkehren.
                                   // Lernt die EINBAULAGE des Lagesensors. Der
                                   // Nullpunkt (0x01) zieht nur einen Versatz
                                   // ab und kann weder vertauschte Achsen noch
                                   // ein falsches Vorzeichen heilen.
  BLE_CMD_GAS_SOURCE      = 0x0F,  // 1 Byte: GAS_SRC_*. 0 schaltet MOD_GAS aus,
                                   // 1/2 schaltet es ein und waehlt die Quelle.
  BLE_CMD_MOPEKA_CONFIG   = 0x10,  // 8 Byte: float leer(mm) + float voll(mm)
  BLE_CMD_MOPEKA_MARK     = 0x11,  // 1 Byte: 0 = aktuelle Hoehe als LEER, 1 = als VOLL
  BLE_CMD_SENSO4S_ACTION  = 0x12,  // Senso4s kurz verbinden: Byte 1 = Aktion
                                   // (0 Konfiguration lesen, 1 schreiben, 2 Nullabgleich).
                                   // Aktion 1 mit 9 weiteren Byte: float Leergewicht(kg) +
                                   // float Gasmenge(kg) + uint8 Nutzungsmodus (1..5).
  BLE_CMD_SET_BMS_PASSWORD = 0x14, // 6 ASCII-Zeichen: Passwort des JBD-BMS (ohne Nutzdaten = Werkspasswort 123123)
  BLE_CMD_GAS_READER      = 0x13,  // 1 Byte: wer die Funk-Gassensoren (Mopeka, Senso4s) mitliest:
                                   // 0 = Sensorbox (Vorgabe), 1 = Display. Bei 1 hoert die Sensorbox
                                   // nicht mehr nach ihnen und gibt die Funkzeit frei.
  BLE_CMD_CO2_CONFIG      = 0x15,  // 2 Byte: Betrieb (0 automatisch, 1 aus), Selbstkalibrierung (0/1)
  BLE_CMD_CO2_CALIBRATE   = 0x16,  // 2 Byte: uint16 Referenz in ppm (an Frischluft)
  BLE_CMD_GAS_CALIBRATE   = 0x0D,  // 4 Byte: float Referenzgewicht in kg, das
                                   // gerade auf der Waage liegt (Flasche inkl.
                                   // Inhalt). Daraus wird der Skalenfaktor
                                   // berechnet und dauerhaft gespeichert.
};

enum : uint8_t {
  LEVEL_LEARN_IDLE = 0,
  LEVEL_LEARN_REFERENCE_READY = 1,
  LEVEL_LEARN_AUTO_OK = 2,
  LEVEL_LEARN_MANUAL_OK = 3,
  LEVEL_LEARN_NO_SENSOR = 4,
  LEVEL_LEARN_UNSTABLE = 5,
  LEVEL_LEARN_TOO_SMALL = 6,
  LEVEL_LEARN_NO_REFERENCE = 7,
  LEVEL_LEARN_BAD_AXIS = 8,
  LEVEL_LEARN_INVERT_OK = 9,
  LEVEL_LEARN_NOT_LEARNED = 10,
};

// Modul-Aktiv-Bits (BLE_CMD_SET_MODULES). Bitpositionen identisch zur Display-
// enum Module. Ein deaktiviertes Modul wird am Sensor nicht mehr abgefragt und
// meldet offline (kein Reconnect fuer BMS/Victron).
enum : uint16_t {
  MOD_INSIDE  = 1 << 0,  // BME280 (Innentemp/Feuchte/Druck)
  MOD_OUTSIDE = 1 << 1,  // DS18B20 aussen
  MOD_AWNING  = 1 << 2,  // DS18B20 Vorzelt
  MOD_WATER   = 1 << 3,  // Frischwassertank
  MOD_LEVEL   = 1 << 4,  // BNO055 Wasserwaage
  MOD_BMS     = 1 << 5,  // JBD-BMS
  MOD_VICTRON = 1 << 6,  // Victron Solar
  MOD_SHORE   = 1 << 7,  // Landstrom (nur Display-seitig relevant)
  MOD_GAS     = 1 << 8,  // Gaswaage
};

// Victron-Quellen-Prioritaet (BLE_CMD_SET_VICTRON_PRIO).
enum : uint8_t {
  VICTRON_PRIO_AUTO     = 0,  // BLE wenn online, sonst VE.Direct (bisheriges Verhalten)
  VICTRON_PRIO_VEDIRECT = 1,  // immer VE.Direct
  VICTRON_PRIO_BLE      = 2,  // immer BLE
};
