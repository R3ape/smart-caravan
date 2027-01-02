#include <Arduino.h>

// Der Aufbau der Oberflaeche (alle Seiten, im Hochformat zusaetzlich die zweite Fassung) laeuft
// im Hauptprozess und brauchte mit dem Standardstapel von 8 KB fast alles; ein Stapelueberlauf
// war eine Bootschleife. 16 KB geben Luft.
SET_LOOP_TASK_STACK_SIZE(16 * 1024);
#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <esp_random.h>
#include <mbedtls/sha256.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <WebServer.h>
#include <WiFi.h>
#include <Update.h>
#include <algorithm>
#include <climits>

#include "ApPassword.h"
#include "BleLink.h"
#include "BoardDisplay.h"
#include "BootSplash.h"
#include "Config.h"
#include "DeviceApi.h"
#include "I18n.h"
#include "SolarPhase.h"
#include "WebI18n.h"
#include "KnausUi.h"
#include "SensorLink.h"
#include "SysLog.h"
#include "SystemStatus.h"
#include "Telemetry.h"
#include "Feuchte.h"
#include "Innen.h"
#include "InnenSensor.h"
#include "GasProfil.h"
#include "GasLeser.h"
#include "PhoneBle.h"
#include "Version.h"
#include "LevelWebPage.h"
#include "ConfigWebPage.h"
#include "OtaFormat.h"
#include "OtaBundle.h"
#include "HistoryParse.h"
#include "Wetter.h"
#include "Sonnenstand.h"
#include "Verbrauch.h"
#include "LadeSteuerung.h"
#include "Warnzentrale.h"
#include "ChecklisteSpeicher.h"
#include "IrSteuerung.h"
#include "KlimaSteuerung.h"
#include "Testmodus.h"
#include <new>
#include "VanArt.h"
#include <sys/time.h>

BoardDisplay board;
KnausUi ui;
WebServer server(80);
Telemetry telemetry;
portMUX_TYPE telemetryMux = portMUX_INITIALIZER_UNLOCKED;
SPIClass sdSpi(FSPI);
Preferences displayPrefs;
SensorLink sensorLink;
GasLeser gasLeser;                  // liest Mopeka/Senso4s mit, wenn das Display Lesegeraet ist
volatile bool g_gasLokal = false;   // true: Gaswerte stammen vom Display selbst, nicht vom Sensor-ESP
constexpr const char* kOtaStage = "/update.scu";
// Sammelpaket: nach der Pruefung wird es in zwei Dateien zerlegt, das Sensor-Paket und das
// Display-Paket, damit die bewaehrten Einzelwege unveraendert bleiben.
constexpr const char* kOtaStageSensor = "/update-s.scu";
constexpr const char* kOtaStageDisplay = "/update-d.scu";
const char* otaSensorPath = kOtaStage;
const char* otaDisplayPath = kOtaStage;
volatile bool otaThenDisplay = false;      // nach dem Sensor folgt das Display (Sammelpaket)
uint32_t otaDisplayImageSize = 0;
constexpr uint32_t kOtaSensorMax = 0x1E0000, kOtaDisplayMax = 0x300000;
// groesster zulaessiger Upload: ein Sammelpaket mit zwei vollen Teilpaketen
constexpr uint32_t kOtaUploadMax = sizeof(OtaBundleHeader) + 2 * sizeof(OtaHeader) + kOtaSensorMax + kOtaDisplayMax;
bool otaFsReady = false;
File otaUploadFile;
bool otaUploadAllowed = false;
const char* otaRefuseReason = nullptr;   // Grund der letzten Ablehnung (Konstante, nie dynamisch)
bool otaUploadComplete = false;
size_t otaUploadBytes = 0;
volatile uint8_t otaPhase = 0;  // 0 bereit, 1 Upload, 2 verifiziert, 3 laeuft, 4 fertig, 5 Fehler
volatile uint32_t otaProgress = 0;
volatile uint32_t otaTotal = 0;
volatile bool otaSensorPending = false;
volatile bool otaTargetSensor = false;   // Ziel des laufenden Updates: Sensor oder Display
volatile bool otaDisplayPending = false;
uint32_t otaDisplayStartAt = 0;
const char* otaMessage = "Bereit";
volatile uint32_t otaArmedUntil = 0;
void otaProgressSensor(uint32_t sent, uint32_t total);
TaskHandle_t sensorTaskHandle = nullptr;  // fuer Stack-High-Water-Mark-Diagnose
bool sdOnline = false;
bool loggingEnabled = true;   // SD-Protokollierung pausierbar (Web /api/logging)

// --- SD-Zugriff serialisieren ---------------------------------------------
// Geschrieben wird ausschliesslich im Sensortask (logTelemetry, sysLogDrain),
// weil ein Anhaengen an die CSV bis zu 346 ms braucht, wenn die FAT einen
// Cluster nachbelegen muss - in loop() waere das ein sichtbarer Ruckler in
// Touch und Weboberflaeche. Gelesen wird weiter im loop()-Task (Verlaufs-Chart,
// /api/history.csv). Die SD-Bibliothek ist nicht threadsicher, also muessen
// sich beide abwechseln.
SemaphoreHandle_t g_sdMutex = nullptr;

// Sperre mit Wartezeitbegrenzung: wer nicht drankommt, laesst den Zugriff
// lieber aus, statt seinen Task zu blockieren. Ein ausgelassener Durchgang
// kostet nichts - der naechste kommt in 30 s.
class SdLock {
 public:
  explicit SdLock(uint32_t wartMs) {
    gehalten_ = g_sdMutex && xSemaphoreTake(g_sdMutex, pdMS_TO_TICKS(wartMs)) == pdTRUE;
  }
  ~SdLock() { if (gehalten_) xSemaphoreGive(g_sdMutex); }
  explicit operator bool() const { return gehalten_; }
  SdLock(const SdLock&) = delete;
  SdLock& operator=(const SdLock&) = delete;
 private:
  bool gehalten_ = false;
};

// Belegung der Karte. Wird im Sensortask alle 5 Minuten erhoben, weil
// SD.totalBytes()/usedBytes() die FAT scannt und dabei gemessen bis zu 237 ms
// braucht. Die Diagnoseseite liest nur noch diese Werte, statt selbst zu messen.
volatile uint64_t g_sdFreeMb = 0;
volatile uint64_t g_sdTotalMb = 0;

// Wiederanlauf der Karte anfordern. Der Sensortask stellt fest, dass es Zeit
// dafuer ist, ausfuehren muss es aber loop(): beginStorage() schaltet ueber den
// I2C-Portexpander - denselben Bus, an dem der Touchcontroller haengt.
volatile bool g_sdReinitPending = false;
void pruefeSdTempo(uint32_t dauerUs);   // meldet eine zu langsame Karte ab
bool displayOnline = false;
// Safe-Mode: nach mehreren schnellen Neustarts hintereinander werden optionale
// Module (BLE/Sensor-Gateway, Shelly) NICHT gestartet, damit das Geraet
// booten + Diagnose/Web erreichbar bleibt. Der Boot-Zaehler wird nach einer
// stabilen Laufzeit wieder auf 0 gesetzt (siehe loop()).
bool safeMode = false;
constexpr int kSafeModeBootThreshold = 4;
uint32_t lastUiAt = 0, lastLogAt = 0, lastDiagnosticAt = 0;
uint32_t maxLvglUs = 0, maxUiUs = 0, maxWebUs = 0, maxSdUs = 0;
// AP-Neukonfiguration wird verzoegert angewandt, damit die HTTP-Antwort (an das
// gerade im AP haengende Handy) noch rausgeht, bevor der Zugangspunkt neu startet.
String pendingApSsid, pendingApPass;
volatile bool apApplyPending = false;
uint32_t apApplyAt = 0;
// Externes-WLAN-Reconnect (STA): begrenzte Versuche, AP hat Vorrang.
uint32_t staNextTryAt = 0;
bool staWasConnected = false;
uint8_t staTryCount = 0;
bool staPaused = false;

void recordMaxDuration(uint32_t& maximum, uint32_t startedAtUs) {
  const uint32_t elapsed = micros() - startedAtUs;
  if (elapsed > maximum) maximum = elapsed;
}

// lv_mem_monitor() rechnet intern 100 * free_size / total_size. Ohne gelaufenes
// lv_init() ist total_size 0 -> Ganzzahldivision durch null (auf Xtensa eine
// IntegerDivideByZero-Exception, also Panik + Reboot). board.begin() kann VOR
// lv_init() abbrechen (Expander- oder Panel-Fehler), und genau dann soll das
// Geraet ja fuer Web/Diagnose erreichbar bleiben. Deshalb nie direkt aufrufen.
bool lvglMemMonitor(lv_mem_monitor_t& out) {
  out = lv_mem_monitor_t{};
  if (!displayOnline) return false;
  lv_mem_monitor(&out);
  return true;
}

// Liest einen String-Pref nur, wenn der Key existiert -> vermeidet die
// harmlosen aber laut geloggten NVS-"NOT_FOUND"-[E]-Zeilen beim ersten Boot.
String prefStr(const char* key, const char* def) {
  return displayPrefs.isKey(key) ? displayPrefs.getString(key, def) : String(def);
}
// Dieselbe Behandlung fuer die uebrigen Typen. Ohne sie protokolliert
// Preferences bei jedem Lesen eines noch nie geschriebenen Keys eine
// [E]-Zeile: deviceBatteryCapacityAh() wird in jedem UI-Takt gerufen und hat
// dadurch im Sekundentakt "nvs_get_blob len fail: battAh NOT_FOUND" erzeugt.
float prefFloat(const char* key, float def) {
  return displayPrefs.isKey(key) ? displayPrefs.getFloat(key, def) : def;
}
int prefInt(const char* key, int def) {
  return displayPrefs.isKey(key) ? displayPrefs.getInt(key, def) : def;
}
bool prefBool(const char* key, bool def) {
  return displayPrefs.isKey(key) ? displayPrefs.getBool(key, def) : def;
}
uint32_t prefUInt(const char* key, uint32_t def) {
  return displayPrefs.isKey(key) ? displayPrefs.getUInt(key, def) : def;
}

// --- Zugriffsschutz der Einstellungen -------------------------------------
// Das Passwort wird lokal am Display gesetzt. Ohne Passwort sperrt die
// Middleware die Web-Administration, waehrend Anzeige und Uhrzeit ueber den
// eigenen AP erreichbar bleiben. Bei ausgefallener Anzeige bleibt der
// bisherige Rettungsweg ueber das WPA2-Passwort des AP bestehen.
//
// IMMER offen bleiben: die Anzeige-Seiten (/ , /waage),
// /api/telemetry (die Wasserwaage pollt es) und /api/time (Uhr-Knopf ebendort)
// sowie die reine Lese-Diagnose. Alles, was Einstellungen liest oder aendert,
// und die Messwert-Exporte liegen hinter der Anmeldung.
// Im RAM gehalten, damit nicht jeder Request eine NVS-Leseoperation ausloest.
// Das Passwort liegt NICHT im Klartext vor: NVS haelt nur Salt und
// SHA-256(Salt || Passwort). Gesetzt wird es ausschliesslich am Display.
String g_webUser = "admin";
String g_webSalt;   // 16 Byte als Hex
String g_webHash;   // 32 Byte als Hex

// Fehlversuchsbremse (nur RAM; ein Neustart setzt sie zurueck, dafuer braucht
// es aber physischen Zugriff - und der hebelt ohnehin alles aus).
uint8_t g_authFails = 0;
uint32_t g_authBlockedUntil = 0;
constexpr uint8_t kAuthMaxFails = 5;
void sessionDropAll();   // alle Anmeldesitzungen verwerfen (bei Passwortwechsel)
constexpr uint32_t kAuthBlockMs = 30000;

String toHex(const uint8_t* data, size_t len) {
  static const char* d = "0123456789abcdef";
  String out; out.reserve(len * 2);
  for (size_t i = 0; i < len; ++i) { out += d[data[i] >> 4]; out += d[data[i] & 0x0F]; }
  return out;
}

String hashPassword(const String& saltHex, const String& password) {
  const String material = saltHex + password;
  uint8_t digest[32];
  mbedtls_sha256(reinterpret_cast<const uint8_t*>(material.c_str()), material.length(), digest, 0);
  return toHex(digest, sizeof(digest));
}

// Vergleich ohne fruehen Abbruch, damit die Laufzeit nichts ueber den Hash sagt.
bool hashEquals(const String& a, const String& b) {
  if (a.length() != b.length()) return false;
  uint8_t diff = 0;
  for (unsigned i = 0; i < a.length(); ++i) diff |= (uint8_t)(a[i] ^ b[i]);
  return diff == 0;
}

bool deviceWebPasswordSet() { return g_webHash.length() > 0; }

// Laeuft der eigene Zugangspunkt? Die Administration wird ohne gesetztes
// Konfigurationspasswort in der Web-Middleware gesperrt.
bool g_apAktiv = false;
bool deviceApActive() { return g_apAktiv; }
bool deviceArmFirmwareUpdate() {
  if (!displayOnline || !g_apAktiv || !deviceWebPasswordSet() || otaPhase == 3) return false;
  otaArmedUntil = millis() + 15 * 60 * 1000UL;
  return true;
}
bool deviceFirmwareUpdateArmed() {
  return otaArmedUntil && static_cast<int32_t>(millis() - otaArmedUntil) < 0;
}

OtaView deviceOtaView() {
  OtaView v;
  v.phase = otaPhase;
  v.armed = deviceFirmwareUpdateArmed();
  v.armedLeftS = v.armed ? (otaArmedUntil - millis()) / 1000 : 0;
  v.sensorTarget = otaTargetSensor;
  v.progress = otaProgress;
  v.total = otaTotal;
  v.message = otaMessage;
  return v;
}

void deviceCancelFirmwareUpdate() {
  otaArmedUntil = 0;
  // Ergebnis (fertig/Fehler) quittieren; ein laufender Transfer wird nicht angefasst.
  if (otaPhase == 4 || otaPhase == 5) otaPhase = 0;
}

// Neustart mit Vorlauf, damit eine Meldung auf dem Display noch lesbar ist.
// Ausgefuehrt wird er in loop(); von einem Callback aus direkt neu zu starten
// wuerde mitten im LVGL-Ereignis abbrechen.
uint32_t g_restartAt = 0;
void deviceRequestRestart(uint32_t inMs) {
  g_restartAt = millis() + (inMs ? inMs : 1);
  if (!g_restartAt) g_restartAt = 1;   // 0 heisst "kein Neustart angefordert"
}

// Setzt (leeres Passwort = abschalten) den Einstellungsschutz. Wird
// ausschliesslich lokal am Display aufgerufen, nie ueber das Netz.
bool deviceSetWebPassword(const char* pass) {
  const String p = pass ? pass : "";
  if (!p.length()) {
    displayPrefs.remove("webSalt"); displayPrefs.remove("webHash");
    g_webSalt = ""; g_webHash = "";
    sessionDropAll();
    sysLog(LogLevel::Warn, "WEB",
           "Einstellungsschutz abgeschaltet - Web-Konfiguration bis zum neuen "
           "Passwort gesperrt");
    return true;
  }
  if (p.length() < 6 || p.length() > 32) return false;
  uint8_t salt[16];
  esp_fill_random(salt, sizeof(salt));
  g_webSalt = toHex(salt, sizeof(salt));
  g_webHash = hashPassword(g_webSalt, p);
  displayPrefs.putString("webSalt", g_webSalt);
  displayPrefs.putString("webHash", g_webHash);
  g_authFails = 0; g_authBlockedUntil = 0;
  sessionDropAll();   // alte Anmeldungen gelten mit dem neuen Passwort nicht mehr
  sysLog(LogLevel::Info, "WEB", "Einstellungsschutz am Display gesetzt");
  return true;
}

// Alle Webzugriffe bleiben auf das eigene WLAN beschraenkt. Neben der
// Quelladresse muss auch die lokale Zieladresse der AP-Adresse entsprechen:
// ein fremdes Netz kann ebenfalls 192.168.4.0/24 verwenden.
bool clientIsOnAp() {
  const IPAddress ip = server.client().remoteIP();
  const IPAddress ap = WiFi.softAPIP();
  return ap == server.client().localIP() &&
         ip[0] == ap[0] && ip[1] == ap[1] && ip[2] == ap[2];
}

// --- Anmeldung per Formular und Cookie ----------------------------------------
// Statt nur des HTTP-Basic-Dialogs gibt es
// eine normale Anmeldeseite: richtiges Passwort -> zufaelliger Sitzungs-
// schluessel als Cookie (30 Minuten ohne Nutzung gueltig, nur im RAM, hoechstens 4
// gleichzeitig). Basic-Anmeldung funktioniert weiter (Skripte, curl).
struct WebSession { char token[33]; uint32_t lastUse; };
WebSession g_sessions[4] = {};
constexpr uint32_t kSessionIdleMs = 30UL * 60UL * 1000UL;

String sessionCreate() {
  uint8_t raw[16];
  esp_fill_random(raw, sizeof(raw));
  char hex[33];
  for (int i = 0; i < 16; ++i) snprintf(hex + i * 2, 3, "%02x", raw[i]);
  int slot = 0;                                   // freier Platz, sonst der aelteste
  for (int i = 0; i < 4; ++i) {
    if (!g_sessions[i].token[0]) { slot = i; break; }
    if (static_cast<int32_t>(g_sessions[i].lastUse - g_sessions[slot].lastUse) < 0) slot = i;
  }
  memcpy(g_sessions[slot].token, hex, sizeof(hex));
  g_sessions[slot].lastUse = millis();
  return String(hex);
}

bool sessionValid(const String& cookie) {
  int pos = -1;
  for (int from = 0;;) {                          // "sc=" am Anfang oder nach "; "
    const int p = cookie.indexOf("sc=", from);
    if (p < 0) break;
    if (p == 0 || cookie[p - 1] == ' ' || cookie[p - 1] == ';') { pos = p + 3; break; }
    from = p + 3;
  }
  if (pos < 0 || cookie.length() < static_cast<unsigned>(pos) + 32) return false;
  const String token = cookie.substring(pos, pos + 32);
  const uint32_t now = millis();
  for (auto& sitzung : g_sessions) {
    if (!sitzung.token[0]) continue;
    if (now - sitzung.lastUse > kSessionIdleMs) { sitzung.token[0] = '\0'; continue; }
    uint8_t diff = 0;                             // Vergleich in konstanter Zeit
    for (int i = 0; i < 32; ++i) diff |= static_cast<uint8_t>(sitzung.token[i] ^ token[i]);
    if (!diff) { sitzung.lastUse = now; return true; }
  }
  return false;
}

void sessionDropAll() { memset(g_sessions, 0, sizeof(g_sessions)); }

void noteAuthFailure() {
  if (g_authFails < 255) ++g_authFails;
  if (g_authFails >= kAuthMaxFails) {
    g_authBlockedUntil = millis() + kAuthBlockMs;
    g_authFails = 0;
    sysLog(LogLevel::Warn, "WEB", "Zu viele Fehlversuche - Anmeldung fuer %lu s gesperrt",
           (unsigned long)(kAuthBlockMs / 1000));
  }
}

bool webAuthOk() {
  if (!deviceWebPasswordSet()) return true;  // nur im Rettungsweg ohne Anzeige
  if (static_cast<int32_t>(millis() - g_authBlockedUntil) < 0) return false;  // gesperrt
  if (sessionValid(server.header("Cookie"))) return true;   // angemeldet per Formular
  const bool ok = server.authenticate(
      [](HTTPAuthMethod, String user, String params[]) -> String* {
        // params[0] ist das eingegebene Passwort. Wir pruefen dessen Hash und
        // geben es bei Treffer zurueck, damit die Bibliothek ihren
        // konstantzeitigen Endvergleich gegen sich selbst fuehrt.
        if (user != g_webUser) return nullptr;
        if (!hashEquals(hashPassword(g_webSalt, params[0]), g_webHash)) return nullptr;
        return new String(params[0]);
      });
  if (ok) { g_authFails = 0; return true; }
  // Ein Anruf OHNE Anmeldedaten ist kein Fehlversuch (jede Seite fragt erst einmal an);
  // nur falsche Basic-Daten zaehlen.
  if (server.hasHeader("Authorization")) noteAuthFailure();
  return false;
}

// CSRF-Pruefung fuer schreibende Anfragen und die Anmeldung: der Origin-Kopf muss zu uns gehoeren.
// Nur die AP-Adresse selbst zaehlt; ein fremder Name (DNS-Rebinding) bleibt ausgeschlossen.
// Leerer Origin (kein Browser-Formular, z. B. curl) ist erlaubt; er stammt nicht aus einer fremden Seite.
bool originAllowed(const char* origin, const char* apIp) {
  if (!origin || !origin[0]) return true;
  static const char kScheme[] = "http://";
  if (strncmp(origin, kScheme, sizeof(kScheme) - 1) != 0) return false;
  const char* h = origin + sizeof(kScheme) - 1;
  size_t n = 0;
  while (h[n] && h[n] != ':' && h[n] != '/') ++n;
  if (n == 0 || n > 63) return false;
  char host[64];
  for (size_t i = 0; i < n; ++i) host[i] = (char)((h[i] >= 'A' && h[i] <= 'Z') ? h[i] + 32 : h[i]);
  host[n] = 0;
  if (apIp && apIp[0] && strcmp(host, apIp) == 0) return true;
  return false;
}

// Bewusst nach dem Muster "alles unter /api/ ist geschuetzt, ausser dieser
// kurzen Liste": eine spaeter ergaenzte API-Route ist damit automatisch
// geschuetzt, statt versehentlich offen zu stehen. Umgekehrt darf der
// statische Rest NICHT pauschal geschuetzt werden - die Middleware laeuft vor
// dem Routing, und unbekannte Pfade liefern nur 404.
bool needsAuth(const String& uri) {
  if (uri == "/full" || uri == "/konfig") return true;   // Konfigurationsseite
  if (!uri.startsWith("/api/")) return false;            // Anzeige
  static const char* kOpenApi[] = {
    "/api/telemetry",      // die Wasserwaage-Seite pollt es im Sekundentakt
    "/api/time",           // "Uhrzeit vom Handy uebernehmen" ebendort
    "/api/status", "/api/system", "/api/network", "/api/sensor/status",
    "/api/warnings",       // nur Lesen; Quittieren liegt unter /api/warnings/ack und ist geschuetzt
    "/api/login",          // Anmeldung selbst (prueft das Passwort und den Origin)
  };
  for (const char* p : kOpenApi) if (uri == p) return false;
  return true;
}

Telemetry snapshotTelemetry() {
  portENTER_CRITICAL(&telemetryMux); Telemetry copy = telemetry; portEXIT_CRITICAL(&telemetryMux); return copy;
}

// Fuer Anzeige, Warnungen und Schnittstelle: im Testmodus mit simulierten Werten. Verlauf,
// Kosten und alles, was zurueckschreibt, nimmt weiter snapshotTelemetry().
Telemetry anzeigeTelemetry() {
  Telemetry t = snapshotTelemetry();
  testmodus::stand().anwenden(t, millis());
  return t;
}

void publishTelemetry(const Telemetry& value) {
  portENTER_CRITICAL(&telemetryMux); telemetry = value; portEXIT_CRITICAL(&telemetryMux);
}

// --- Innen 1 aus Sensor-Box und/oder Sensor am Display ---------------------
// Wahl in den Einstellungen (innen::Modus), im NVS unter "innenMod". Der Sensor am
// Display wird nur gelesen, wenn er gewaehlt ist (Bus in Ruhe lassen).
static int g_innenModus = -1;
int deviceInnenModus() {
  if (g_innenModus < 0) {
    const int m = prefInt("innenMod", innen::SensorBox);
    g_innenModus = (m >= 0 && m < innen::ModusAnzahl) ? m : innen::SensorBox;
  }
  return g_innenModus;
}
static InnenSensor g_innenSensor;
static portMUX_TYPE g_innenMux = portMUX_INITIALIZER_UNLOCKED;
static innen::Quelle g_dispQuelle;
static uint8_t g_dispTyp = 0, g_dispAdr = 0;
static uint32_t g_innenAnwendenAt = 0;

// Ergebnis nach der gewaehlten Regel in die Telemetrie schreiben. Bei "Sensor-Box"
// bleibt alles wie vor dem Einbau: die Rohwerte der Box gelten unveraendert.
static void innenAnwenden(Telemetry& n) {
  const int modus = deviceInnenModus();
  innen::Quelle disp; uint8_t typ, adr;
  portENTER_CRITICAL(&g_innenMux); disp = g_dispQuelle; typ = g_dispTyp; adr = g_dispAdr; portEXIT_CRITICAL(&g_innenMux);
  n.innenModus = static_cast<uint8_t>(modus);
  n.dispInsideC = disp.tempC; n.dispHumidity = disp.feuchte; n.dispPressure = disp.druckHPa;
  n.dispInsideOk = modus != innen::SensorBox && innen::tempOk(disp);
  n.dispInsideTyp = modus != innen::SensorBox ? typ : 0;
  n.dispInsideAdr = modus != innen::SensorBox ? adr : 0;
  if (modus == innen::SensorBox) {
    n.insideC = n.boxInsideC; n.humidity = n.boxHumidity; n.pressure = n.boxPressure;
    n.feuchteTempC = NAN;
    return;
  }
  innen::Quelle box;
  box.gueltig = n.sensorOnline && (n.moduleOnline & BLE_ONLINE_BME280) != 0
                && moduleEnabled(deviceModulesMask(), Module::Inside);
  box.tempC = n.boxInsideC; box.feuchte = n.boxHumidity; box.druckHPa = n.boxPressure;
  const innen::Ergebnis e = innen::mischen(static_cast<uint8_t>(modus), box, disp);
  n.insideC = e.tempC; n.humidity = e.feuchte; n.pressure = e.druckHPa; n.feuchteTempC = e.feuchteTempC;
}

int deviceInnenVariante() {
  const int m = deviceInnenModus();
  if (m != innen::SensorBox) return m;
  const int v = prefInt("innenVar", innen::Mittelwert);
  return (v == innen::NurDisplay) ? innen::NurDisplay : innen::Mittelwert;
}
void deviceSetInnenAn(bool an) { deviceSetInnenModus(an ? deviceInnenVariante() : innen::SensorBox); }

void deviceSetInnenModus(int modus) {
  if (modus < 0 || modus >= innen::ModusAnzahl) return;
  displayPrefs.putInt("innenMod", modus);
  if (modus != innen::SensorBox) displayPrefs.putInt("innenVar", modus);
  g_innenModus = modus;
  g_innenAnwendenAt = 0;   // beim naechsten loop() sofort neu rechnen
}

// Aus loop() aufrufen. Fasst den I2C-Bus nur an, wenn der Display-Sensor gewaehlt ist.
static void innenSensorTick() {
  const uint32_t jetzt = millis();
  const int modus = deviceInnenModus();
  const bool neu = g_innenSensor.tick(jetzt, modus != innen::SensorBox);
  innen::Quelle q;
  q.gueltig = g_innenSensor.gueltig(jetzt);
  if (q.gueltig) { q.tempC = g_innenSensor.tempC(); q.feuchte = g_innenSensor.feuchte(); q.druckHPa = g_innenSensor.druckHPa(); }
  portENTER_CRITICAL(&g_innenMux); g_dispQuelle = q; g_dispTyp = static_cast<uint8_t>(g_innenSensor.typ()); g_dispAdr = g_innenSensor.adresse(); portEXIT_CRITICAL(&g_innenMux);
  static int zuletzt = -1;
  if (modus == innen::SensorBox && zuletzt == innen::SensorBox) return;   // nichts zu tun
  if (!neu && zuletzt == modus && jetzt - g_innenAnwendenAt < 2000) return;
  zuletzt = modus; g_innenAnwendenAt = jetzt;
  Telemetry n = snapshotTelemetry(); innenAnwenden(n); publishTelemetry(n);
}

static void fuelleGasFelder(Telemetry& next, const BleGasReport& g) {
  next.gasReportKnown = true;
  next.gasSource = g.source;
  next.gasFlags = g.flags;
  next.gasQuality = g.quality;
  next.gasHardwareId = g.hardwareId;
  next.gasAgeS = g.ageS;
  next.gasTempC = g.tempC;
  next.gasRssi = g.rssi;
  next.gasSensorMilliV = g.sensorMilliV;
  next.gasOp = g.reserved;
  // NAN vom Draht nie in die Anzeige tragen.
  next.gasHeightMm = isfinite(g.heightMm) ? g.heightMm : 0;
  next.gasEmptyMm = isfinite(g.emptyMm) ? g.emptyMm : 0;
  next.gasFullMm = isfinite(g.fullMm) ? g.fullMm : 0;
  next.gasFillKg = isfinite(g.fillKg) ? g.fillKg : 0;
}

static void mergeBleCo2(const BleCo2& c) {
  Telemetry next = snapshotTelemetry();
  next.co2Known = true;
  next.co2State = c.state; next.co2Ppm = c.ppm; next.co2AgeS = c.ageS; next.co2RunS = c.runS;
  next.co2Mode = c.mode; next.co2Asc = c.asc;
  next.co2LastCmd = c.lastCmd; next.co2Result = c.result; next.co2Seq = c.seq;
  next.co2Level = c.state == CO2_STATE_READY ? warnregel::co2Farbe(c.ppm, next.co2Level) : 0;
  publishTelemetry(next);
}

void mergeBleGas(const BleGasReport& g) {
  Telemetry next = snapshotTelemetry();
  fuelleGasFelder(next, g);
  publishTelemetry(next);
}

// Das Display hat die Funk-Gassensoren selbst mitgelesen: Prozent und Kilogramm kommen aus dem
// eigenen Bericht, nicht aus der Telemetrie des Sensor-ESP.
static void mergeLokalesGas(const BleGasReport& g) {
  Telemetry next = snapshotTelemetry();
  fuelleGasFelder(next, g);
  const bool gueltig = (g.flags & GAS_FLAG_VALID) && isfinite(g.percent);
  next.gasKnown = gueltig;
  next.gasPercent = gueltig ? g.percent : 0;
  const bool kgOk = gueltig && isfinite(g.kg);
  next.gasKgKnown = kgOk;
  next.gasKg = kgOk ? g.kg : 0;
  publishTelemetry(next);
}

void mergeBleTelemetry(const BleTelemetry& t) {
  Telemetry next = snapshotTelemetry();
  next.sensorOnline = true;
  next.moduleOnline = t.online;      // Pro-Modul-Status durchreichen (BLE_ONLINE_*)
  next.lastSensorMs = millis();      // Heartbeat-Zeitstempel (Sensor sendet 1 Hz)
  next.simulation = (t.flags & BLE_FLAG_SIMULATION) != 0;
  next.pitchMm = t.pitchMm; next.rollMm = t.rollMm;
  next.rawPitchDeg = t.rawPitchDeg; next.rawRollDeg = t.rawRollDeg;
  next.vehicleLengthMm = t.vehicleLengthMm; next.vehicleWidthMm = t.vehicleWidthMm;
  next.boxInsideC = t.insideC;
  next.insideC = t.insideC; next.outsideC = t.outsideC; next.awningC = t.awningC;
  next.waterLiters = t.waterLiters; next.waterPercent = t.waterPercent; next.waterDistanceMm = t.waterDistanceMm;
  next.batteryV = t.batteryV; next.batterySoc = t.batterySoc; next.batteryA = t.batteryA;
  next.batteryPower = t.batteryPower; next.batteryTemp = t.batteryTemp;
  next.cellMin = t.cellMin; next.cellMax = t.cellMax; next.cellDiff = t.cellDiff;
  next.batteryRemainAh = t.reserved0; next.batteryFullAh = t.reserved1;  // Kapazitaet (Restlaufzeit)
  next.batteryCycles = t.batteryCycles; next.cellCount = t.cellCount;
  next.batteryCharging = (t.flags & BLE_FLAG_BATT_CHARGING) != 0;
  next.batteryDischarging = (t.flags & BLE_FLAG_BATT_DISCHARGING) != 0;
  next.solarW = t.solarW; next.solarA = t.solarA; next.solarPvV = t.solarPvV; next.solarBattV = t.solarBattV;
  next.solarState = t.solarState;
  next.pitchDeg = t.pitchDeg; next.rollDeg = t.rollDeg;
  next.boxHumidity = t.humidity; next.boxPressure = t.pressure;
  next.humidity = t.humidity; next.pressure = t.pressure;
  if (!g_gasLokal) {   // liest das Display selbst, gelten dessen Werte
    next.gasKnown = (t.flags & BLE_FLAG_GAS_KNOWN) != 0;
    next.gasPercent = t.gasPercent;
    next.gasKgKnown = (t.flags & BLE_FLAG_GASKG_KNOWN) != 0;
    next.gasKg = t.gasKg;
  }
  next.gasRaw = t.gasRaw;
  next.gasScale = t.gasScale;
  next.levelLearnDeg = t.levelLearnDeg;
  next.levelLearnRevision = t.levelLearnRevision;
  next.levelLearnState = t.levelLearnState;
  next.levelMotionDeg = t.levelMotionDeg;
  next.levelRequiredDeg = t.levelRequiredDeg;
  next.bmsDiag = t.bmsDiag;
  next.solarDiag = t.solarDiag;
  next.fill2Known = (t.flags & BLE_FLAG_FILL2_KNOWN) != 0;
  next.fill2Percent = t.fill2Percent;
  next.doorKnown = (t.flags & BLE_FLAG_DOOR_KNOWN) != 0;
  next.doorOpen = (t.flags & BLE_FLAG_DOOR_OPEN) != 0;
  strncpy(next.sensorFirmware, t.firmware, sizeof(next.sensorFirmware) - 1);
  next.sensorFirmware[sizeof(next.sensorFirmware) - 1] = '\0';
  next.sensorHeapFreeKb = t.sensorFreeKb;  // Sensor-ESP RAM (Diagnose)
  // shoreCostToday wird ausschliesslich in updateShoreEnergy() gebildet.
  innenAnwenden(next);   // Innen 1 nach der gewaehlten Regel (Sensor-Box / Display)
  publishTelemetry(next);
}

void mergeBleCalibration(const BleCalibration& c) {
  Telemetry next = snapshotTelemetry();
  next.tankEmptyMm = c.tankEmptyMm; next.tankFullMm = c.tankFullMm; next.tankCapacityL = c.tankCapacityL;
  next.vehicleLengthMm = c.vehicleLengthMm; next.vehicleWidthMm = c.vehicleWidthMm;
  publishTelemetry(next);
}

// true = Messwerte erhalten. Nur bei Erfolg wird das Poll-Intervall zurueckgesetzt
// (siehe sensorTask-Backoff), damit ein offline Shelly nicht dauernd angefragt wird.
// Lebensdauer-, Tages- und Reiseenergie getrennt fuehren.
// Vorher wurde "Kosten heute" aus dem LEBENSDAUER-Zaehler des Shelly berechnet
// (shoreKwh * Preis, an vier Stellen) - die Anzeige zeigte also die Kosten
// aller je gemessenen Energie, nicht die des Tages.
void updateShoreEnergy(Telemetry& n, float zaehlerKwh) {
  const time_t jetzt = time(nullptr);
  const bool uhrGueltig = jetzt > 1700000000;
  int heute = -1;
  if (uhrGueltig) { struct tm tmv; localtime_r(&jetzt, &tmv); heute = tmv.tm_yday; }

  float basis = prefFloat("shoreDayKwh", NAN);
  const int basisTag = prefInt("shoreDayYd", -1);

  // Zaehlerruecksetzung erkennen: ein Geraeteneustart setzt den Zaehler auf 0
  // zurueck. Ohne Erkennung waere die Differenz negativ und wuerde als
  // Verbrauch gezaehlt.
  if (isfinite(basis) && zaehlerKwh + 0.001F < basis) {
    sysLog(LogLevel::Warn, "SHORE", "Zaehler zurueckgesetzt (%.3f -> %.3f kWh) - Tagesbasis neu",
           (double)basis, (double)zaehlerKwh);
    basis = NAN;
  }
  // Tageswechsel (lokale Zeit) oder erste Messung -> Basis neu setzen.
  if (!isfinite(basis) || (heute >= 0 && basisTag >= 0 && heute != basisTag)) {
    basis = zaehlerKwh;
    displayPrefs.putFloat("shoreDayKwh", basis);
    if (heute >= 0) displayPrefs.putInt("shoreDayYd", heute);
  } else if (heute >= 0 && basisTag < 0) {
    displayPrefs.putInt("shoreDayYd", heute);   // Uhr kam nachtraeglich dazu
  }

  const float heuteKwh = zaehlerKwh - basis;
  n.shoreKwhToday = heuteKwh > 0 ? heuteKwh : 0;
  n.shoreDayKnown = uhrGueltig;   // ohne NTP ist "heute" nur "seit dem Start"
  n.shoreCostToday = n.shoreKwhToday * n.energyPricePerKwh;

  const float reiseBasis = prefFloat("tripKwh", NAN);
  n.tripActive = prefBool("tripActive", isfinite(reiseBasis));
  n.tripStartEpoch = prefUInt("tripStartAt", 0);
  n.tripStopEpoch = prefUInt("tripStopAt", 0);
  const float reiseEnde = n.tripActive ? zaehlerKwh : prefFloat("tripStopKwh", zaehlerKwh);
  n.shoreKwhTrip = isfinite(reiseBasis) && reiseEnde > reiseBasis ? reiseEnde - reiseBasis : 0;
}

bool pollShelly() {
  const String host = deviceShellyHost();
  if (host.isEmpty()) {  // kein Shelly konfiguriert -> Landstrom als "nicht konfiguriert" melden
    Telemetry n = snapshotTelemetry();
    if (n.shoreConfigured || n.shoreOnline) { n.shoreConfigured = false; n.shoreOnline = false; publishTelemetry(n); }
    return false;
  }
  bool ok = false, ampKnown = false; float w = 0, kwh = 0, volt = 0, amp = 0, freq = 0;
  uint8_t gen = 0;                 // 2 = Gen2/Plus/Pro, 1 = Gen1
  double rohZaehler = 0;           // Rohwert des Geraetezaehlers, VOR der Umrechnung
  HTTPClient http; http.setConnectTimeout(900); http.setTimeout(1500);
  // Gen2/Plus/Pro: /rpc/Switch.GetStatus?id=0 -> apower/voltage/freq/aenergy.total
  // aenergy.total ist bei Gen2 in Wattstunden dokumentiert -> /1000 = kWh.
  if (http.begin(String("http://") + host + "/rpc/Switch.GetStatus?id=0")) {
    if (http.GET() == 200) {
      StaticJsonDocument<1024> doc;
      if (!deserializeJson(doc, http.getString()) && doc.containsKey("apower")) {
        w = doc["apower"] | 0.0F;
        rohZaehler = doc["aenergy"]["total"] | 0.0;
        kwh = (float)(rohZaehler / 1000.0);              // Wh -> kWh
        volt = doc["voltage"] | 0.0F;
        amp = doc["current"] | 0.0F;
        ampKnown = doc.containsKey("current");
        freq = doc["freq"] | 0.0F;
        gen = 2; ok = true;
      }
    }
    http.end();
  }
  // Gen1-Fallback: /status -> meters[0].power/total.
  // ACHTUNG: meters[].total ist bei Gen1 NICHT in Wh, sondern in WATTMINUTEN
  // ("incrementing energy counter in Watt-minute", Shelly-Gen1-Doku). Vorher
  // wurde hier dieselbe /1000-Umrechnung wie bei Gen2 benutzt - der Wert war
  // damit um den Faktor 60 zu hoch.
  if (!ok && http.begin(String("http://") + host + "/status")) {
    if (http.GET() == 200) {
      StaticJsonDocument<128> filter; filter["meters"][0]["power"] = true; filter["meters"][0]["total"] = true; filter["voltage"] = true;
      StaticJsonDocument<320> doc;
      if (!deserializeJson(doc, http.getString(), DeserializationOption::Filter(filter))) {
        JsonVariant m = doc["meters"][0];
        if (!m.isNull()) {
          w = m["power"] | 0.0F;
          rohZaehler = m["total"] | 0.0;
          kwh = (float)(rohZaehler / 60000.0);           // Wattminuten -> kWh
          volt = doc["voltage"] | 0.0F;
          gen = 1; ok = true;
        }
      }
    }
    http.end();
  }

  Telemetry n = snapshotTelemetry();
  n.shoreConfigured = true; n.shoreOnline = ok;
  if (ok) {
    n.shoreW = w; n.shoreKwh = kwh; n.shoreVoltage = volt;
    n.shoreCurrent = amp; n.shoreCurrentKnown = ampKnown; n.shoreFreq = freq;
    n.shoreGeneration = gen;
    n.shoreRawCounter = rohZaehler;      // fuer die Diagnose, unveraendert
    updateShoreEnergy(n, kwh);           // Tages-/Reisezaehler pflegen
  }
  publishTelemetry(n);
  return ok;
}

// Externes WLAN nur begrenzt wiederverbinden. Der eigene AP hat Vorrang; nach
// zwei erfolglosen Versuchen pausiert die STA bis zum Neustart oder bis der
// Nutzer explizit ein Netz waehlt. Die automatische Wiederverbindung des
// Arduino-Cores ist in setup() aus, sonst laeuft sie parallel zu diesem Code.
void maintainWifiSta() {
  const String extSsid = prefStr("extSsid", EXTERNAL_WIFI_SSID);
  // Waehrend ein Sensor-Update per BLE laeuft, keine WLAN-Scans/Verbindungsversuche: sie
  // teilen sich mit BLE die Funkeinheit und stoerten die Uebertragung.
  if (otaPhase == 3) return;
  if (!extSsid.length()) return;  // kein externes WLAN konfiguriert
  if (WiFi.status() == WL_CONNECTED) {
    if (!staWasConnected) {
      staWasConnected = true; staTryCount = 0; staPaused = false;
      // SSID gekuerzt protokollieren: das Systemlog liegt unverschluesselt auf
      // einer entnehmbaren SD-Karte, und eine Liste besuchter Netze ist eine
      // Bewegungsspur. Fuer die Fehlersuche reichen Anfang und Laenge.
      const String ssid = WiFi.SSID();
      sysLog(LogLevel::Info, "WIFI", "Extern verbunden: %.3s%s (%u Z., %d dBm)",
             ssid.c_str(), ssid.length() > 3 ? "..." : "", ssid.length(), (int)WiFi.RSSI());
    }
    return;
  }
  if (staWasConnected) {  // gerade verloren
    staWasConnected = false; staTryCount = 0;
    staNextTryAt = millis() + 1000;
    sysLog(LogLevel::Warn, "WIFI", "Externe Verbindung verloren, versuche erneut");
    return;
  }
  if (staPaused) return;
  if (static_cast<int32_t>(millis() - staNextTryAt) < 0) return;  // Backoff laeuft noch
  // Beim aktiven Zugriff ueber den eigenen AP keine Kanalwechsel durch neue
  // Verbindungsversuche zum gespeicherten Heim-/Campingplatznetz ausloesen.
  if (WiFi.softAPgetStationNum() > 0) return;
  if (WiFi.scanComplete() == WIFI_SCAN_RUNNING) return;
  if (staTryCount >= 2) {
    WiFi.disconnect(false, false);  // nur STA stoppen, AP beibehalten
    staPaused = true;
    sysLog(LogLevel::Warn, "WIFI", "Externes WLAN nicht erreichbar; weitere Versuche bis Neustart oder manueller Auswahl pausiert");
    return;
  }
  const String extPass = prefStr("extPass", EXTERNAL_WIFI_PASSWORD);
  WiFi.begin(extSsid.c_str(), extPass.c_str());
  ++staTryCount;
  staNextTryAt = millis() + 10000;
}

// --- Shelly-Suche als Hintergrundauftrag (Phase 6.1) ---------------------
// Die Suche klappert 11 Adressen mit je 250 ms Connect- und 400 ms
// Lesezeitfenster ab, blockiert also bis zu ~7 Sekunden. Aus dem Webhandler
// und dem UI-Knopf lief sie im loop()-Task und legte LVGL und Touch so lange
// still. Jetzt setzen beide nur noch eine Anforderung; ausgefuehrt wird sie im
// sensorTask, wo Blockieren niemanden stoert.
volatile bool g_shellyScanReq = false;
volatile bool g_shellyScanBusy = false;
portMUX_TYPE g_shellyMux = portMUX_INITIALIZER_UNLOCKED;
char g_shellyScanResult[24] = "";   // gefundene IP, leer = nichts gefunden

void deviceRequestShellyDetect() {
  if (g_shellyScanBusy) return;      // hoechstens eine Suche gleichzeitig
  portENTER_CRITICAL(&g_shellyMux); g_shellyScanResult[0] = '\0'; portEXIT_CRITICAL(&g_shellyMux);
  g_shellyScanReq = true;
}
bool deviceShellyDetectBusy() { return g_shellyScanBusy || g_shellyScanReq; }
String deviceShellyDetectResult() {
  char kopie[24];
  portENTER_CRITICAL(&g_shellyMux); memcpy(kopie, g_shellyScanResult, sizeof(kopie)); portEXIT_CRITICAL(&g_shellyMux);
  kopie[sizeof(kopie) - 1] = '\0';
  return String(kopie);
}

void logTelemetry();   // laeuft im Sensortask, siehe unten

// Lesegeraet fuer Mopeka und Senso4s: Display (1) oder Sensorbox (0, Vorgabe). Nur das Display
// hoert selbst mit, wenn es gewaehlt ist UND die Quelle ein Funksensor ist.
static bool macStrToBytes(const char* s, uint8_t out[6]);   // weiter unten definiert
static gasbericht::Kalibrierung lokaleGasKalibrierung() {
  gasbericht::Kalibrierung k;
  k.leerMm = prefFloat("gkE", 0.0F);
  k.vollMm = prefFloat("gkV", 0.0F);
  k.fuellKg = prefFloat("gkK", 11.0F);
  return k;
}
static void gasLeserTick() {
  static bool geladen = false;
  if (!geladen) {   // gemerkte Funksensoren einmal in den Leser uebernehmen
    geladen = true;
    uint8_t mac[6];
    const String a = prefStr("gMop", ""), b = prefStr("gSen", "");
    if (a.length() && macStrToBytes(a.c_str(), mac)) gasLeser.setTarget(BLE_DEV_MOPEKA, mac);
    if (b.length() && macStrToBytes(b.c_str(), mac)) gasLeser.setTarget(BLE_DEV_SENSO4S, mac);
  }
  const uint8_t q = deviceGasSource();
  const bool aktiv = deviceGasReader() == 1 && (q == GAS_SRC_MOPEKA || q == GAS_SRC_SENSO4S);
  g_gasLokal = aktiv;
  gasLeser.tick(aktiv, q);
  static uint32_t letzterBericht = 0;
  if (aktiv && millis() - letzterBericht >= 1000) {
    letzterBericht = millis();
    BleGasReport g;
    if (gasLeser.buildReport(q, lokaleGasKalibrierung(), prefFloat("gkS", 11.0F), g)) mergeLokalesGas(g);
  }
}

// ---- Urlaubsmodus: Wasser- und Gasverbrauch ----
// Laeuft im Sensortask. Alle 15 s kommt ein Fuellstand ins Fenster, alle 10 min zaehlt dessen
// Median in den Zaehler (Verbrauch.h). Summe und Bezugshoehe liegen im Flash, ein Neustart
// verliert also nichts. Zuruecksetzen und Stoppen gehen ueber deviceResetTrip()/deviceStopTrip().
static verbrauch::Fenster g_vWasserFenster, g_vGasFenster;
static verbrauch::Zaehler g_vWasser, g_vGas;
static uint32_t g_vProbeAt = 0, g_vFensterAt = 0;
static bool g_vGeladen = false;
static volatile bool g_vNeuBeginnen = false;
constexpr uint32_t kVerbrauchProbeMs = 15000, kVerbrauchFensterMs = 600000;
constexpr int kVerbrauchMinProben = 8;

static void tripVerbrauchSpeichern() {
  displayPrefs.putFloat("tripWL", g_vWasser.summe()); displayPrefs.putFloat("tripWB", g_vWasser.basis());
  displayPrefs.putFloat("tripGK", g_vGas.summe());    displayPrefs.putFloat("tripGB", g_vGas.basis());
}
static void tripVerbrauchVeroeffentlichen() {
  Telemetry t = snapshotTelemetry();
  t.tripWaterL = g_vWasser.summe(); t.tripWaterKnown = g_vWasser.bekannt();
  t.tripGasKg = g_vGas.summe();     t.tripGasKnown = g_vGas.bekannt();
  publishTelemetry(t);
}
static bool wasserBrauchbar(const Telemetry& t) {
  return t.sensorOnline && std::isfinite(t.waterLiters) && t.waterLiters >= 0 &&
         std::isfinite(t.waterPercent) && t.waterPercent >= 0 && t.waterPercent <= 100;
}
static bool gasBrauchbar(const Telemetry& t) { return t.gasKgKnown && std::isfinite(t.gasKg) && t.gasKg >= 0; }

static void tripVerbrauchTick() {
  if (!g_vGeladen) {
    g_vGeladen = true;
    g_vWasser.laden(prefFloat("tripWL", 0.0F), prefFloat("tripWB", NAN));
    g_vGas.laden(prefFloat("tripGK", 0.0F), prefFloat("tripGB", NAN));
    tripVerbrauchVeroeffentlichen();
  }
  const uint32_t jetzt = millis();
  if (g_vNeuBeginnen) {   // neuer Urlaub: bei null anfangen, die aktuelle Hoehe ist der Bezug
    g_vNeuBeginnen = false;
    g_vWasser.neuBeginnen(); g_vGas.neuBeginnen();
    g_vWasserFenster.leeren(); g_vGasFenster.leeren();
    g_vFensterAt = jetzt;
    const Telemetry t = snapshotTelemetry();
    if (wasserBrauchbar(t)) g_vWasser.neuerWert(t.waterLiters, verbrauch::kWasserSchritt, verbrauch::kWasserGrenze);
    if (gasBrauchbar(t)) g_vGas.neuerWert(t.gasKg, verbrauch::kGasSchritt, verbrauch::kGasGrenze);
    tripVerbrauchSpeichern();
    tripVerbrauchVeroeffentlichen();
  }
  if (jetzt - g_vProbeAt < kVerbrauchProbeMs) return;
  g_vProbeAt = jetzt;
  const Telemetry t = snapshotTelemetry();
  if (!t.tripActive) {   // kein laufender Urlaub: nichts sammeln, der Stand bleibt stehen
    g_vWasserFenster.leeren(); g_vGasFenster.leeren(); g_vFensterAt = jetzt;
    return;
  }
  if (wasserBrauchbar(t)) g_vWasserFenster.add(t.waterLiters);
  if (gasBrauchbar(t))    g_vGasFenster.add(t.gasKg);
  if (jetzt - g_vFensterAt < kVerbrauchFensterMs) return;
  g_vFensterAt = jetzt;
  bool geaendert = false;
  float m = 0;
  if (g_vWasserFenster.anzahl() >= kVerbrauchMinProben && g_vWasserFenster.median(m))
    geaendert |= g_vWasser.neuerWert(m, verbrauch::kWasserSchritt, verbrauch::kWasserGrenze);
  if (g_vGasFenster.anzahl() >= kVerbrauchMinProben && g_vGasFenster.median(m))
    geaendert |= g_vGas.neuerWert(m, verbrauch::kGasSchritt, verbrauch::kGasGrenze);
  g_vWasserFenster.leeren(); g_vGasFenster.leeren();
  if (geaendert) { tripVerbrauchSpeichern(); tripVerbrauchVeroeffentlichen(); }
}

void sensorTask(void*) {
  uint32_t lastCalibration = 0, lastShelly = 0, shellyInterval = 5000;
  uint32_t letzteAbbrueche = 0;
  bool lastConnected = false;
  for (;;) {
    sensorLink.tick();  // verbindet/reconnectet (blockierender Scan intern)
    gasLeserTick();     // Mopeka/Senso4s mithoeren, wenn das Display Lesegeraet ist
    tripVerbrauchTick();   // Wasser und Gas seit Reisebeginn
    if (otaSensorPending) {
      otaSensorPending = false;
      otaPhase = 3;
      otaMessage = "Sensor wird ueber BLE aktualisiert";
      File package = LittleFS.open(otaSensorPath, FILE_READ);
      const bool packageReady = static_cast<bool>(package);
      const bool ok = packageReady && sensorLink.updateSensor(package, otaProgressSensor);
      package.close();
      LittleFS.remove(otaSensorPath);
      if (ok && otaThenDisplay) {
        // Sammelpaket: der Sensor ist fertig und startet neu, jetzt kommt das Display dran.
        // Die kurze Pause laesst die Anzeige den ersten Schritt zeigen und den Sensor neu starten.
        otaThenDisplay = false;
        otaTargetSensor = false;
        otaProgress = 0;
        otaTotal = otaDisplayImageSize;
        otaMessage = "Sensor fertig, Display folgt";
        otaPhase = 2;
        otaDisplayPending = true;
        otaDisplayStartAt = millis() + 8000;
      } else {
        if (otaThenDisplay) { otaThenDisplay = false; LittleFS.remove(otaDisplayPath); }   // Sensor gescheitert: Display bleibt unberuehrt
        otaMessage = ok ? "Sensor startet neu"
                     : packageReady ? sensorLink.otaFailure() : "Update-Datei nicht lesbar";
        otaPhase = ok ? 4 : 5;
      }
      if (!ok)
        sysLog(LogLevel::Error, "OTA", "%s: BLE %lu Byte, Sensor %lu Byte, Fehler %u",
               otaMessage, (unsigned long)sensorLink.otaSent(),
               (unsigned long)sensorLink.otaSensorReceived(), sensorLink.otaSensorError());
    }
    // Kartenarbeit gehoert hierher, nicht in loop(): das Anhaengen an die CSV
    // blockiert bis zu 346 ms, wenn die FAT einen Cluster nachbelegen muss.
    { const uint32_t begonnenUs = micros();
      logTelemetry();
      // Systemereignisse: die Sperre nur nehmen, wenn wirklich auf die Karte
      // geschrieben wird - sonst stockte die Ausgabe nach Serial mit.
      if (sdOnline) { SdLock sperre(200); if (sperre) sysLogDrain(true); }
      else          { sysLogDrain(false); }
      recordMaxDuration(maxSdUs, begonnenUs);
      pruefeSdTempo(micros() - begonnenUs); }
    // Abbrueche ueber den Zaehler erkennen, nicht ueber den Zustand: ein
    // Reconnect innerhalb desselben tick()-Aufrufs bliebe sonst unsichtbar.
    const uint32_t abbrueche = sensorLink.disconnects();
    if (abbrueche != letzteAbbrueche) {
      sysLog(LogLevel::Warn, "BLE", "Sensor-Verbindung abgebrochen (%lu seit Start)",
             (unsigned long)abbrueche);
      letzteAbbrueche = abbrueche;
    }
    const bool connected = sensorLink.connected();
    if (connected != lastConnected) {
      sysLog(connected ? LogLevel::Info : LogLevel::Warn, "BLE",
             connected ? "Sensor-ESP verbunden" : "Sensor-ESP getrennt");
      lastConnected = connected;
      if (connected) {
        // Display ist Quelle der Wahrheit -> aktuelle Konfig an den Sensor pushen.
        const uint16_t m = deviceModulesMask();
        const uint8_t c1[3] = {BLE_CMD_SET_MODULES, (uint8_t)(m & 0xFF), (uint8_t)(m >> 8)};
        sensorLink.sendCommand(c1, sizeof(c1));
        const uint8_t c2[2] = {BLE_CMD_SET_VICTRON_PRIO, (uint8_t)deviceVictronPrio()};
        sensorLink.sendCommand(c2, sizeof(c2));
        const uint8_t c3[2] = {BLE_CMD_GAS_SOURCE, deviceGasSource()};
        sensorLink.sendCommand(c3, sizeof(c3));
        const uint8_t c4[2] = {BLE_CMD_GAS_READER, deviceGasReader()};
        sensorLink.sendCommand(c4, sizeof(c4));
      } else {
        Telemetry next = snapshotTelemetry(); next.sensorOnline = false; next.gasReportKnown = false; next.co2Known = false; publishTelemetry(next);
      }
    }
    if (connected) {
      BleTelemetry telemetryPacket;
      if (sensorLink.copyTelemetry(telemetryPacket)) mergeBleTelemetry(telemetryPacket);
      BleGasReport gasPacket;
      if (sensorLink.copyGas(gasPacket) && !g_gasLokal) mergeBleGas(gasPacket);
      BleCo2 co2Packet;
      if (sensorLink.copyCo2(co2Packet)) mergeBleCo2(co2Packet);
      if (millis() - lastCalibration > 10000) {
        BleCalibration calibration;
        if (sensorLink.copyCalibration(calibration)) mergeBleCalibration(calibration);
        lastCalibration = millis();
      }
    }
    // Shelly-Auto-Erkennung: solange kein Host gesetzt ist und ein AP-Client da
    // ist, das Subnetz absuchen (einmal sofort, danach alle 60 s). Laeuft im
    // Sensor-Task -> blockiert die LVGL-UI nicht.
    // Angeforderte Suche (Web/UI) oder automatische Erkennung - beides hier,
    // im Hintergrundtask, nie im loop()-Task.
    if (g_shellyScanReq) {
      g_shellyScanReq = false;
      g_shellyScanBusy = true;
      const String gefunden = deviceDetectShelly(true);
      portENTER_CRITICAL(&g_shellyMux);
      strncpy(g_shellyScanResult, gefunden.c_str(), sizeof(g_shellyScanResult) - 1);
      g_shellyScanResult[sizeof(g_shellyScanResult) - 1] = '\0';
      portEXIT_CRITICAL(&g_shellyMux);
      g_shellyScanBusy = false;
    }
    // Kein Shelly wird mehr von selbst eingetragen: die Rolle (Landstrom oder Ladegeraet) waehlt
    // der Nutzer, sonst landet der Plug am Ladegeraet als Stromzaehler.
    ladest::tick(snapshotTelemetry());   // Ladegeraet-Plug (eigener Shelly)
    if (millis() - lastShelly > shellyInterval) {
      const bool ok = pollShelly();
      // Backoff: bei Erfolg 4 s (die Lastwarnung braucht hoechstens 5 s alte Werte), sonst verdoppeln bis max. 60 s (offline Shelly
      // nicht dauernd anfragen -> spart HTTP-Timeouts im Gateway-Task).
      shellyInterval = ok ? 4000 : (shellyInterval < 30000 ? shellyInterval * 2 : 60000);
      lastShelly = millis();
    }
    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

// Stand der Klima-Automatik fuer die App (GET/PUT /api/climate).
String klimaJson() {
  const klimast::Status z = klimast::status();
  const klima::Einstellung& e = klimast::einstellung();
  StaticJsonDocument<512> doc;
  doc["used"] = ir::genutzt();
  doc["sending"] = ir::modus() == ir::Modus::Senden;
  doc["learned"] = klimast::angelernt();
  doc["on"] = z.an;
  doc["state"] = static_cast<int>(z.lage);
  doc["last_command"] = static_cast<int>(z.gesendet);
  if (std::isfinite(z.innen)) doc["inside"] = z.innen; else doc["inside"] = nullptr;
  if (std::isfinite(z.aussen)) doc["outside"] = z.aussen; else doc["outside"] = nullptr;
  doc["night"] = z.nacht;
  doc["target"] = e.wunsch; doc["heating"] = e.heizen;
  doc["night_from"] = e.nachtVon; doc["night_to"] = e.nachtBis;
  doc["night_level"] = e.nachtStufe; doc["day_level"] = e.tagStufe;
  doc["recommended"] = klima::empfehlung(z.aussen, e.wunsch);
  String out; serializeJson(doc, out); return out;
}

String combinedTelemetryJson() {
  const Telemetry t = anzeigeTelemetry();
  StaticJsonDocument<4608> doc; doc["simulation"] = t.simulation; doc["sensor_online"] = t.sensorOnline;
  doc["level"]["pitch_mm"] = t.pitchMm; doc["level"]["roll_mm"] = t.rollMm; doc["level"]["raw_pitch_deg"] = t.rawPitchDeg; doc["level"]["raw_roll_deg"] = t.rawRollDeg;
  doc["climate"]["inside"] = t.insideC; doc["climate"]["outside"] = t.outsideC; doc["climate"]["awning"] = t.awningC;
  doc["water"]["fresh_liters"] = t.waterLiters; doc["water"]["fresh_percent"] = t.waterPercent; doc["water"]["distance_mm"] = t.waterDistanceMm;
  doc["battery"]["voltage"] = t.batteryV; doc["battery"]["soc"] = t.batterySoc; doc["battery"]["current"] = t.batteryA;
  doc["battery"]["remain_ah"] = t.batteryRemainAh; doc["battery"]["full_ah"] = t.batteryFullAh;
  doc["solar"]["power"] = t.solarW; doc["shore"]["power"] = t.shoreW; doc["shore"]["energy_kwh"] = t.shoreKwh;
  doc["shore"]["energy_kwh_today"] = t.shoreKwhToday;
  doc["shore"]["energy_kwh_trip"] = t.shoreKwhTrip;
  doc["trip"]["active"] = t.tripActive;
  doc["trip"]["start_epoch"] = t.tripStartEpoch;
  doc["trip"]["stop_epoch"] = t.tripStopEpoch;
  if (t.tripWaterKnown) doc["trip"]["water_l"] = t.tripWaterL; else doc["trip"]["water_l"] = nullptr;
  if (t.tripGasKnown) doc["trip"]["gas_kg"] = t.tripGasKg; else doc["trip"]["gas_kg"] = nullptr;
  doc["shore"]["day_known"] = t.shoreDayKnown;
  doc["shore"]["generation"] = t.shoreGeneration; doc["shore"]["cost_today"] = t.shoreCostToday;
  doc["shore"]["online"] = t.shoreOnline; doc["shore"]["configured"] = t.shoreConfigured;
  doc["shore"]["fuse_a"] = warnz::einstellungen().absicherungA;
  { const float a = warnz::landstromStromA(t), frei = warnz::landstromFreiW(t);
    if (isfinite(a)) doc["shore"]["load_a"] = a; else doc["shore"]["load_a"] = nullptr;
    if (isfinite(frei)) doc["shore"]["free_w"] = frei; else doc["shore"]["free_w"] = nullptr; }
  doc["shore"]["voltage"] = t.shoreVoltage;
  if (t.shoreCurrentKnown) doc["shore"]["current"] = t.shoreCurrent;
  else doc["shore"]["current"] = nullptr;
  doc["battery"]["current"] = t.batteryA; doc["battery"]["soc"] = t.batterySoc;
  doc["battery"]["power"] = t.batteryPower; doc["battery"]["temp"] = t.batteryTemp;
  doc["battery"]["cell_min"] = t.cellMin; doc["battery"]["cell_max"] = t.cellMax; doc["battery"]["cell_diff"] = t.cellDiff;
  doc["battery"]["cycles"] = t.batteryCycles; doc["battery"]["cell_count"] = t.cellCount;
  doc["battery"]["charging"] = t.batteryCharging; doc["battery"]["discharging"] = t.batteryDischarging;
  doc["solar"]["current"] = t.solarA; doc["solar"]["pv_voltage"] = t.solarPvV; doc["solar"]["battery_voltage"] = t.solarBattV;
  doc["solar"]["state"] = solarphase::json(t.solarState);
  doc["solar"]["state_id"] = t.solarState;
  doc["climate"]["humidity"] = t.humidity; doc["climate"]["pressure"] = t.pressure;
  doc["climate"]["inside_mode"] = t.innenModus;
  { const WetterInfo w = deviceWetter();
    if (w.hoeheM != wetter::kHoeheUnbekannt) { doc["climate"]["altitude_m"] = w.hoeheM; if (isfinite(w.meeresHPa)) doc["climate"]["pressure_sealevel"] = w.meeresHPa; }
    doc["climate"]["weather_trend"] = w.tendenz;      // 0 unbekannt, 1 schnell schlechter, 2 schlechter, 3 gleich, 4 besser
    if (isfinite(w.dp3)) doc["climate"]["pressure_change_3h"] = w.dp3; }
  if (t.innenModus != 0) {
    doc["climate"]["inside_box"] = t.boxInsideC; doc["climate"]["inside_display"] = t.dispInsideC;
    doc["climate"]["display_type"] = t.dispInsideTyp;     // 0 keiner, 1 BMP280, 2 BME280
    doc["climate"]["display_addr"] = t.dispInsideAdr;     // I2C-Adresse des erkannten Bausteins
    doc["climate"]["display_ok"] = t.dispInsideOk;
    if (isfinite(t.dispHumidity)) doc["climate"]["display_humidity"] = t.dispHumidity;
    if (isfinite(t.dispPressure)) doc["climate"]["display_pressure"] = t.dispPressure;
  }
  doc["level"]["pitch_deg"] = t.pitchDeg; doc["level"]["roll_deg"] = t.rollDeg;
  if (t.co2Known) {
    static const char* kZustand[] = {"missing", "starting", "ready", "error", "off"};
    static const char* kFarbe[] = {"green", "orange", "red"};
    static const char* kErgebnis[] = {"none", "ok", "failed", "too_early", "no_sensor", "busy"};
    JsonObject c = doc.createNestedObject("co2");
    c["state"] = kZustand[t.co2State <= CO2_STATE_OFF ? t.co2State : 0];
    if (co2Gueltig(t)) { c["ppm"] = t.co2Ppm; c["level"] = kFarbe[t.co2Level <= 2 ? t.co2Level : 0]; c["age_s"] = t.co2AgeS; }
    else { c["ppm"] = nullptr; c["level"] = nullptr; c["age_s"] = nullptr; }
    c["mode"] = t.co2Mode ? "off" : "auto";
    c["asc"] = t.co2Asc != 0;
    c["run_s"] = t.co2RunS;
    JsonObject r = c.createNestedObject("result");
    r["command"] = t.co2LastCmd == BLE_CMD_CO2_CALIBRATE ? "calibrate" : t.co2LastCmd == BLE_CMD_CO2_CONFIG ? "config" : "none";
    r["code"] = kErgebnis[t.co2Result <= CO2_RESULT_BUSY ? t.co2Result : 0];
    r["seq"] = t.co2Seq;
  }
  doc["gas"]["known"] = t.gasKnown;
  doc["api_level"] = 3;   // 2 = Warnungen, Checkliste, CO2, Landstrom-Last; 3 = Ladesteuerung, Klima
  if (testmodus::stand().aktiv(millis())) doc["test_mode"] = true;
  doc["gas"]["percent"] = t.gasPercent;
  doc["gas"]["kg_known"] = t.gasKgKnown; doc["gas"]["kg"] = t.gasKg;
  {
    // Quelle und Mopeka-Details. "source" gilt auch ohne Bericht vom Sensor
    // (aelterer Sensor): dann ist es die am Display gewaehlte Quelle.
    static const char* kQuelle[] = {"off", "hx711", "mopeka", "senso4s"};
    const uint8_t quelle = t.gasReportKnown ? t.gasSource : deviceGasSource();
    doc["gas"]["source"] = kQuelle[quelle <= GAS_SRC_SENSO4S ? quelle : 0];
    doc["gas"]["reader"] = deviceGasReader() == 1 ? "display" : "sensorbox";
    if (t.gasReportKnown && quelle == GAS_SRC_SENSO4S) {
      JsonObject s4 = doc["gas"].createNestedObject("senso4s");
      s4["paired"] = (t.gasFlags & GAS_FLAG_PAIRED) != 0;
      s4["seen"] = (t.gasFlags & GAS_FLAG_SEEN) != 0;
      s4["valid"] = (t.gasFlags & GAS_FLAG_VALID) != 0;
      s4["rssi"] = t.gasRssi;
      s4["age_s"] = t.gasAgeS == 0xFFFF ? -1 : (int)t.gasAgeS;
      s4["fill_kg"] = t.gasFillKg;
      static const char* kStatus[] = {"ok", "not_ready", "battery_empty", "setup_error", "startup", "unknown"};
      s4["status"] = kStatus[t.gasQuality <= 5 ? t.gasQuality : 5];
      s4["battery_pct"] = t.gasSensorMilliV <= 100 ? (int)t.gasSensorMilliV : -1;
      s4["usage"] = t.gasHardwareId & 0x07;
      s4["plus"] = (t.gasHardwareId & 0x08) != 0;
      s4["warn"] = (t.gasHardwareId >> 4) & 0x07;   // 1 Temperatur, 2 Neigung, 4 Bewegung
      // Beim Senso4s tragen leer/voll das Leergewicht und die Gasmenge in kg, wie der Sensor sie hat.
      const bool konfig = t.gasEmptyMm >= 3.0F && t.gasFullMm >= 0.5F;
      s4["config_known"] = konfig;
      if (konfig) { s4["empty_kg"] = t.gasEmptyMm; s4["capacity_kg"] = t.gasFullMm; }
      JsonObject op = s4.createNestedObject("op");   // letzte Verbindungsaktion
      op["code"] = t.gasOp & 0x0F;
      op["seq"] = (t.gasOp >> 4) & 0x03;
      op["busy"] = (t.gasOp & SENSO4S_BUSY_BIT) != 0;
    }
    if (t.gasReportKnown && quelle == GAS_SRC_MOPEKA) {
      JsonObject m = doc["gas"].createNestedObject("mopeka");
      m["paired"] = (t.gasFlags & GAS_FLAG_PAIRED) != 0;
      m["seen"] = (t.gasFlags & GAS_FLAG_SEEN) != 0;
      m["valid"] = (t.gasFlags & GAS_FLAG_VALID) != 0;
      m["calibrated"] = (t.gasFlags & GAS_FLAG_CALIBRATED) != 0;
      m["quality"] = t.gasQuality;
      m["hardware_id"] = t.gasHardwareId;
      m["temp_c"] = t.gasTempC;
      m["rssi"] = t.gasRssi;
      m["battery_v"] = t.gasSensorMilliV / 1000.0F;
      m["age_s"] = t.gasAgeS == 0xFFFF ? -1 : (int)t.gasAgeS;
      if (t.gasFlags & GAS_FLAG_VALID) m["height_mm"] = t.gasHeightMm;
      m["empty_mm"] = t.gasEmptyMm; m["full_mm"] = t.gasFullMm;
      m["fill_kg"] = t.gasFillKg;
      // Eingelernte Hoehen je Flaschengroesse (oder grobe Startwerte, "learned": false).
      JsonArray prof = m.createNestedArray("profiles");
      for (int i = 0; i < gasprofil::kGroessen; ++i) {
        float l = 0, v = 0;
        const bool gelernt = deviceGasProfile(gasprofil::kKg[i], l, v);
        JsonObject o = prof.createNestedObject();
        o["kg"] = gasprofil::kKg[i]; o["empty_mm"] = l; o["full_mm"] = v; o["learned"] = gelernt;
      }
    }
  }
  doc["fill2"]["known"] = t.fill2Known; doc["fill2"]["percent"] = t.fill2Percent;
  doc["door"]["known"] = t.doorKnown; doc["door"]["open"] = t.doorOpen;
  doc["energy_price"] = t.energyPricePerKwh;
  // Ausdrueckliche Gueltigkeit statt "0 heisst vielleicht ok, vielleicht nicht".
  // Quelle ist computeSystemStatus() - dieselbe Bewertung, die die LVGL-Oberflaeche
  // benutzt. Damit koennen Web- und Display-Anzeige nicht mehr auseinanderlaufen.
  const SystemStatusReport rep = computeSystemStatus(t, deviceModulesMask(), millis());
  doc["link"] = linkStateName(rep.link);
  JsonObject valid = doc.createNestedObject("valid");
  const bool linkOk = rep.link != LinkState::Offline;
  valid["link"] = linkOk;
  for (uint8_t i = 0; i < rep.count; ++i) {
    const ModuleStatus& m = rep.modules[i];
    const bool ok = linkOk && m.state == ModState::Ok;
    switch (m.id) {
      case Module::Level:   valid["level"]   = ok && isfinite(t.rollMm) && isfinite(t.pitchMm); break;
      case Module::Inside:  valid["inside"]  = ok; break;
      case Module::Outside: valid["outside"] = ok; break;
      case Module::Awning:  valid["awning"]  = ok; break;
      case Module::Water:   valid["water"]   = ok; break;
      case Module::Bms:     valid["battery"] = ok; break;
      case Module::Victron: valid["solar"]   = ok; break;
      case Module::Shore:   valid["shore"]   = ok; break;
      case Module::Gas:     valid["gas"]     = ok; break;
      default: break;
    }
  }
  if (doc.overflowed()) {   // Felder am Ende fehlten sonst stillschweigend in der Antwort
    static bool gemeldet = false;
    if (!gemeldet) { gemeldet = true; sysLog(LogLevel::Warn, "API", "Telemetrie-JSON zu gross, Felder fehlen"); }
  }
  String output; serializeJson(doc, output); return output;
}

String calibrationJson(const Telemetry& t) {
  StaticJsonDocument<512> doc;
  doc["tank"]["emptyMm"] = t.tankEmptyMm; doc["tank"]["fullMm"] = t.tankFullMm; doc["tank"]["capacityL"] = t.tankCapacityL;
  doc["level"]["lengthMm"] = t.vehicleLengthMm; doc["level"]["widthMm"] = t.vehicleWidthMm;
  String output; serializeJson(doc, output); return output;
}

// Erfolg heisst: der Sensor hat die Werte auch WIRKLICH uebernommen.
// Vorher galt ein gelungener BLE-Schreibvorgang bereits als Erfolg und das
// Display uebernahm die gewuenschten Werte in seine Anzeige - auch wenn der
// Sensor sie wegen seiner Bereichspruefung verworfen hatte.
// Der Sensor schreibt nach jedem Schreibzugriff seinen tatsaechlichen Stand in
// dieselbe Charakteristik zurueck; wir lesen ihn und vergleichen.
bool putCalibration(const Telemetry& desired) {
  BleCalibration c;
  c.tankEmptyMm = desired.tankEmptyMm; c.tankFullMm = desired.tankFullMm; c.tankCapacityL = desired.tankCapacityL;
  c.vehicleLengthMm = desired.vehicleLengthMm; c.vehicleWidthMm = desired.vehicleWidthMm;
  if (!sensorLink.writeCalibration(c)) return false;      // Verbindung weg / Schreiben fehlgeschlagen
  BleCalibration actual;
  if (!sensorLink.copyCalibration(actual)) return false;  // keine Bestaetigung lesbar
  auto gleich = [](float a, float b) { return isfinite(a) && isfinite(b) && fabsf(a - b) < 0.5F; };
  const bool uebernommen =
      gleich(actual.tankEmptyMm, c.tankEmptyMm) && gleich(actual.tankFullMm, c.tankFullMm) &&
      gleich(actual.tankCapacityL, c.tankCapacityL) &&
      gleich(actual.vehicleLengthMm, c.vehicleLengthMm) && gleich(actual.vehicleWidthMm, c.vehicleWidthMm);
  mergeBleCalibration(actual);   // immer den ECHTEN Stand anzeigen, nie den gewuenschten
  if (!uebernommen)
    sysLog(LogLevel::Warn, "CAL", "Sensor hat die Kalibrierung nicht uebernommen");
  return uebernommen;
}

bool deviceSaveTank(float emptyMm, float fullMm, float capacityL) {
  if (!isfinite(emptyMm)||!isfinite(fullMm)||!isfinite(capacityL)||fabsf(emptyMm-fullMm)<20||capacityL<5||capacityL>1000) return false;
  Telemetry desired=snapshotTelemetry(); desired.tankEmptyMm=emptyMm; desired.tankFullMm=fullMm; desired.tankCapacityL=capacityL; return putCalibration(desired);
}

bool deviceSaveLevel(float lengthMm, float widthMm) {
  if (!isfinite(lengthMm)||!isfinite(widthMm)||lengthMm<1000||lengthMm>20000||widthMm<1000||widthMm>4000) return false;
  Telemetry desired=snapshotTelemetry(); desired.vehicleLengthMm=lengthMm; desired.vehicleWidthMm=widthMm; return putCalibration(desired);
}

bool deviceCo2Config(bool aus, bool asc) {
  const uint8_t cmd[3] = {BLE_CMD_CO2_CONFIG, static_cast<uint8_t>(aus ? 1 : 0), static_cast<uint8_t>(asc ? 1 : 0)};
  return snapshotTelemetry().co2Known && sensorLink.sendCommand(cmd, sizeof(cmd));
}
bool deviceCo2Calibrate(uint16_t ppm) {
  const uint8_t cmd[3] = {BLE_CMD_CO2_CALIBRATE, static_cast<uint8_t>(ppm & 0xFF), static_cast<uint8_t>(ppm >> 8)};
  return snapshotTelemetry().co2Known && sensorLink.sendCommand(cmd, sizeof(cmd));
}
bool deviceZeroLevel() { const uint8_t cmd[1] = {BLE_CMD_ZERO_LEVEL}; return sensorLink.sendCommand(cmd, sizeof(cmd)); }
bool deviceLearnLevel(uint8_t schritt) {
  const uint8_t cmd[2] = {BLE_CMD_LEVEL_LEARN, schritt};
  return sensorLink.sendCommand(cmd, sizeof(cmd));
}
float deviceLevelLearnDeg() { return snapshotTelemetry().levelLearnDeg; }
bool deviceGasTare() { const uint8_t cmd[1] = {BLE_CMD_GAS_TARE}; return sensorLink.sendCommand(cmd, sizeof(cmd)); }
bool deviceGasSetBottle(float bottleTareKg, float capacityKg) {
  if (!(capacityKg > 0) || !isfinite(capacityKg) || !isfinite(bottleTareKg)) return false;
  uint8_t cmd[9]; cmd[0] = BLE_CMD_GAS_SET_BOTTLE;
  memcpy(cmd + 1, &bottleTareKg, 4); memcpy(cmd + 5, &capacityKg, 4);
  displayPrefs.putFloat("gkK", capacityKg);   // fuer das Mitlesen am Display (Gaswerte in kg)
  return sensorLink.sendCommand(cmd, sizeof(cmd));
}

bool deviceSetEnergyPrice(float pricePerKwh) {
  if (!isfinite(pricePerKwh) || pricePerKwh < 0 || pricePerKwh > 10) return false;
  displayPrefs.putFloat("energyPrice", pricePerKwh);
  Telemetry next = snapshotTelemetry();
  next.energyPricePerKwh = pricePerKwh;
  next.shoreCostToday = next.shoreKwhToday * pricePerKwh;   // Tagesenergie, nicht Lebensdauer
  publishTelemetry(next);
  return true;
}

int deviceLoadBrightness() { return prefInt("brightness", 80); }
bool deviceLoadNight() { return prefBool("night", false); }
void deviceSaveDisplay(int brightnessPercent, bool night) {
  displayPrefs.putInt("brightness", brightnessPercent);
  displayPrefs.putBool("night", night);
}

void deviceSetBacklight(int percent) {
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  board.setBacklightPct(static_cast<uint8_t>(percent));
}

bool deviceSetVictron(const char* keyHex) {
  if (!keyHex || strlen(keyHex) != 32) return false;
  for (const char* c = keyHex; *c; ++c) if (!isxdigit(static_cast<unsigned char>(*c))) return false;
  uint8_t cmd[33];
  cmd[0] = BLE_CMD_SET_VICTRON_KEY;
  memcpy(cmd + 1, keyHex, 32);
  return sensorLink.sendCommand(cmd, sizeof(cmd));
}

bool deviceSetBmsPassword(const char* password) {
  const size_t n = password ? strlen(password) : 0;
  if (n != 0 && n != 6) return false;
  uint8_t cmd[7];
  cmd[0] = BLE_CMD_SET_BMS_PASSWORD;
  if (n) memcpy(cmd + 1, password, n);
  return sensorLink.sendCommand(cmd, 1 + n);
}

bool deviceWifiConnect(const char* ssid, const char* password) {
  if (!ssid || !strlen(ssid)) return false;
  displayPrefs.putString("extSsid", ssid);
  displayPrefs.putString("extPass", password ? password : "");
  WiFi.begin(ssid, password ? password : "");
  staWasConnected = false;
  staTryCount = 1;
  staPaused = false;
  staNextTryAt = millis() + 10000;
  return true;
}

void deviceWifiDisconnect() {
  // Ein leerer gespeicherter Wert uebersteuert auch etwaige Vorgaben aus
  // Secrets.h. Entfernen des Schluessels wuerde diese sofort reaktivieren.
  displayPrefs.putString("extSsid", "");
  displayPrefs.putString("extPass", "");
  WiFi.disconnect(false, true);  // nur STA, eigenes WLAN bleibt eingeschaltet
  staWasConnected = false;
  staTryCount = 0;
  staPaused = false;
  staNextTryAt = 0;
  sysLog(LogLevel::Info, "WIFI", "Externes WLAN entfernt; eigener AP bleibt aktiv");
}

bool deviceStartWifiScan() {
  WiFi.scanDelete();
  // Ein erfolgloser Verbindungsaufbau zum zuletzt gespeicherten Heimnetz kann
  // den aktiven Scan abbrechen. Nur die STA trennen; der AP bleibt erhalten.
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.disconnect(false, false);
    staWasConnected = false;
  }
  staNextTryAt = millis() + 20000;
  return WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING;
}

bool deviceSetDemo(bool enabled) {
  const uint8_t cmd[2] = {BLE_CMD_SET_DEMO, static_cast<uint8_t>(enabled ? 1 : 0)};
  return sensorLink.sendCommand(cmd, sizeof(cmd));
}

// --- BLE-Sensor-Kopplung (7d) ---------------------------------------------
// Scan/Select laufen ueber den sensorTask (NimBLEScan-Singleton), diese
// Bruecke setzt nur Anfragen ab bzw. persistiert die gewaehlte MAC.
size_t deviceBmsReport(char* out, size_t cap) { return sensorLink.copyBmsReport(out, cap); }
void deviceBleScan() { sensorLink.requestScan(5); }
bool deviceBleScanBusy() { return sensorLink.scanBusy(); }

size_t deviceBleResults(DeviceBleFound* out, size_t max) {
  SensorLink::Found found[8];
  const size_t n = sensorLink.copyScanResults(found, 8);
  const String selected = prefStr("sensorMac", "");
  const size_t count = n < max ? n : max;
  for (size_t i = 0; i < count; ++i) {
    out[i].mac = found[i].mac;
    out[i].name = found[i].name;
    out[i].rssi = found[i].rssi;
    out[i].active = selected.length() && found[i].mac.equalsIgnoreCase(selected);
  }
  return count;
}

bool deviceSelectSensor(const char* mac) {
  // Grobe MAC-Pruefung "xx:xx:xx:xx:xx:xx" (17 Zeichen, 5 Doppelpunkte).
  if (!mac || strlen(mac) != 17) return false;
  int colons = 0;
  for (const char* c = mac; *c; ++c) {
    if (*c == ':') { ++colons; continue; }
    if (!isxdigit(static_cast<unsigned char>(*c))) return false;
  }
  if (colons != 5) return false;
  displayPrefs.putString("sensorMac", mac);
  sensorLink.requestSelect(String(mac));
  return true;
}

String deviceSelectedSensor() { return prefStr("sensorMac", ""); }

// --- Manuelle BMS/Victron-Geraetesuche (Bruecke zum SensorLink) --------------
static void macBytesToStr(const uint8_t m[6], char out[18]) {
  bool allZero = true;
  for (int i = 0; i < 6; ++i) if (m[i]) allZero = false;
  if (allZero) { out[0] = '\0'; return; }
  snprintf(out, 18, "%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
}
// Geraetenamen stammen aus fremden BLE-Advertisements und sind vollstaendig
// angreiferkontrolliert. ArduinoJson maskiert zwar " und \ korrekt, aber
// Steuerzeichen und ungueltiges UTF-8 haben in der Antwort nichts zu suchen:
// sie machen die Ausgabe je nach Verbraucher unlesbar oder unparsebar.
// Regeln: Laenge begrenzen, Steuerzeichen verwerfen, nur wohlgeformtes UTF-8
// durchlassen (angeschnittene Mehrbytefolgen fallen weg - BLE-Namen sind auf
// 16 Byte begrenzt und koennen mitten in einem Zeichen enden).
String sanitizeDeviceName(const char* raw) {
  static constexpr size_t kMaxLen = 32;
  String out;
  if (!raw) return out;
  out.reserve(kMaxLen);
  const uint8_t* p = reinterpret_cast<const uint8_t*>(raw);
  size_t i = 0;
  while (p[i] && out.length() < kMaxLen) {
    const uint8_t c = p[i];
    if (c < 0x20 || c == 0x7F) { ++i; continue; }        // Steuerzeichen
    if (c < 0x80) { out += static_cast<char>(c); ++i; continue; }
    // Mehrbytefolge: Laenge bestimmen und Folgebytes pruefen
    size_t need = 0;
    if ((c & 0xE0) == 0xC0) need = 1;
    else if ((c & 0xF0) == 0xE0) need = 2;
    else if ((c & 0xF8) == 0xF0) need = 3;
    else { ++i; continue; }                              // ungueltiger Startbyte
    bool ok = true;
    for (size_t k = 1; k <= need; ++k)
      if ((p[i + k] & 0xC0) != 0x80) { ok = false; break; }
    if (!ok || out.length() + need + 1 > kMaxLen) { ++i; continue; }
    for (size_t k = 0; k <= need; ++k) out += static_cast<char>(p[i + k]);
    i += need + 1;
  }
  return out;
}

int hexNibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// Strikter MAC-Parser: genau sechs Hex-Bytefelder, durch ":" getrennt, nichts
// dahinter. Vorher wurde sscanf("%x") mit int* benutzt - formal undefiniert
// (verlangt unsigned int*) und ausserdem zu nachsichtig: "1ff:2:3:4:5:6" wurde
// stillschweigend auf 0xFF gekuerzt, "aa:bb:cc:dd:ee:ff-muell" akzeptiert.
static bool macStrToBytes(const char* s, uint8_t out[6]) {
  memset(out, 0, 6);
  if (!s) return false;
  const char* p = s;
  for (int i = 0; i < 6; ++i) {
    if (i) { if (*p != ':') return false; ++p; }
    int hi = hexNibble(*p);
    if (hi < 0) return false;
    ++p;
    int lo = hexNibble(*p);
    if (lo < 0) return false;   // genau zwei Stellen je Feld -> keine Kuerzung moeglich
    ++p;
    out[i] = static_cast<uint8_t>((hi << 4) | lo);
  }
  return *p == '\0';       // kein Resttext
}

static bool gasRolle(uint8_t role) { return role == BLE_DEV_MOPEKA || role == BLE_DEV_SENSO4S; }
static bool displayLiest(uint8_t role) { return gasRolle(role) && deviceGasReader() == 1; }

void deviceScanPeripheral(uint8_t role) {
  if (displayLiest(role)) gasLeser.requestScan(role);
  else sensorLink.requestDeviceScan(role);
}
bool deviceSelectPeripheral(uint8_t role, const char* mac) {
  uint8_t m[6];
  if (!macStrToBytes(mac, m)) return false;
  if (gasRolle(role)) {
    // Die Wahl wird immer auch am Display gemerkt: so geht ein Wechsel des Lesegeraets ohne
    // erneutes Suchen. Der Sensor bekommt sie ebenfalls (liest er nicht mit, ist sie dort
    // nur hinterlegt).
    displayPrefs.putString(role == BLE_DEV_MOPEKA ? "gMop" : "gSen", mac);
    gasLeser.setTarget(role, m);
    gasLeser.reset();
  }
  sensorLink.requestDeviceSelect(role, m);
  return true;
}
void deviceClearPeripheral(uint8_t role) {
  if (gasRolle(role)) {
    displayPrefs.remove(role == BLE_DEV_MOPEKA ? "gMop" : "gSen");
    const uint8_t null[6] = {0, 0, 0, 0, 0, 0};
    gasLeser.setTarget(role, null);
    gasLeser.reset();
  }
  sensorLink.requestDeviceClear(role);
}

bool devicePeripheralOnline(uint8_t role) {
  const uint8_t bits = snapshotTelemetry().moduleOnline;
  if (role == BLE_DEV_MOPEKA || role == BLE_DEV_SENSO4S) {
    const Telemetry t = snapshotTelemetry();
    return t.gasReportKnown && (t.gasFlags & GAS_FLAG_VALID) != 0;   // gilt fuer beide Lesegeraete
  }
  return role == BLE_DEV_VICTRON ? (bits & BLE_ONLINE_VICTRON) != 0
                                 : (bits & BLE_ONLINE_BMS) != 0;
}
// --- DS18B20-Zuordnung ------------------------------------------------------
namespace {
void romBytesToStr(const uint8_t rom[8], char out[17]) {
  static const char* hex = "0123456789ABCDEF";
  for (uint8_t i = 0; i < 8; ++i) { out[i * 2] = hex[rom[i] >> 4]; out[i * 2 + 1] = hex[rom[i] & 0x0F]; }
  out[16] = '\0';
}
bool romStrToBytes(const char* text, uint8_t out[8]) {
  if (!text || strlen(text) != 16) return false;
  for (uint8_t i = 0; i < 8; ++i) {
    char teil[3] = {text[i * 2], text[i * 2 + 1], 0};
    char* ende = nullptr;
    const long wert = strtol(teil, &ende, 16);
    if (*ende != 0 || wert < 0 || wert > 255) return false;
    out[i] = static_cast<uint8_t>(wert);
  }
  return true;
}
}  // namespace

void deviceRequestRomList() { sensorLink.requestRomList(); }

size_t deviceRomResults(DeviceRomSensor* out, size_t max) {
  BleRomReport r;
  if (!sensorLink.copyRomList(r)) return 0;
  char aussen[17], vorzelt[17];
  romBytesToStr(r.selectedOutside, aussen);
  romBytesToStr(r.selectedAwning, vorzelt);
  const uint8_t kMax = sizeof(r.entries) / sizeof(r.entries[0]);
  const uint8_t anzahl = r.count < kMax ? r.count : kMax;
  size_t n = 0;
  for (uint8_t i = 0; i < anzahl && n < max; ++i) {
    romBytesToStr(r.entries[i].rom, out[n].rom);
    out[n].tempC = r.entries[i].tempC;
    out[n].istAussen = strcmp(out[n].rom, aussen) == 0;
    out[n].istVorzelt = strcmp(out[n].rom, vorzelt) == 0;
    ++n;
  }
  return n;
}

bool deviceAssignRom(uint8_t rolle, const char* rom) {
  uint8_t bytes[8];
  if (!romStrToBytes(rom, bytes)) return false;
  sensorLink.requestDs18b20Assign(rolle, bytes);
  return true;
}

// --- Gaswaage ---------------------------------------------------------------
void deviceGasCalibrate(float referenzKg) { sensorLink.requestGasCalibrate(referenzKg); }
float deviceGasRaw() { return snapshotTelemetry().gasRaw; }
float deviceGasScale() { return snapshotTelemetry().gasScale; }
size_t devicePeripheralResults(uint8_t role, DevicePeripheral* out, size_t max, bool* scanning, char selMac[18]) {
  BleScanReport r;
  const bool bekannt = displayLiest(role) ? gasLeser.copyScan(r) : sensorLink.copyDeviceScan(r);
  if (!bekannt) { if (scanning) *scanning = false; if (selMac) selMac[0] = '\0'; return 0; }
  if (scanning) *scanning = r.scanning != 0;
  if (selMac) macBytesToStr(role == BLE_DEV_BMS ? r.selectedBms
                            : (role == BLE_DEV_MOPEKA || role == BLE_DEV_SENSO4S) ? r.selectedGas : r.selectedVictron, selMac);
  size_t n = 0;
  // Zweite Schranke unabhaengig von r.count: role-Mismatch ueberspringt via
  // continue, ohne n zu erhoehen -> n < max allein begrenzt i nicht.
  const uint8_t kMaxEntries = sizeof(r.entries) / sizeof(r.entries[0]);
  const uint8_t count = r.count < kMaxEntries ? r.count : kMaxEntries;
  for (uint8_t i = 0; i < count && n < max; ++i) {
    if (r.entries[i].role != role) continue;
    macBytesToStr(r.entries[i].mac, out[n].mac);
    strncpy(out[n].name, r.entries[i].name, sizeof(out[n].name) - 1);
    out[n].name[sizeof(out[n].name) - 1] = '\0';
    out[n].rssi = r.entries[i].rssi;
    ++n;
  }
  return n;
}

// --- Access-Point-Konfiguration -------------------------------------------
// Seit der BLE-Umstellung haengt der Sensor nicht mehr im AP -> AP-Name/Passwort
// sind gefahrlos zur Laufzeit aenderbar.
String deviceApSsid() { return prefStr("apSsid", CARAVAN_AP_SSID); }

// Reihenfolge: vom Nutzer gesetztes Passwort (NVS, auch leer = ausdruecklich offen),
// dann ein Wert aus Secrets.h, sonst ein beim ersten Start erzeugtes Zufallspasswort.
// Das erzeugte wird sofort im NVS abgelegt und bleibt danach stabil; das Display
// zeigt es im Einrichtungsassistenten und unter dem AP-Dialog an.
String deviceApPassword() {
  static String erzeugt;  // Rueckfall, falls das Schreiben ins NVS misslingt
  if (displayPrefs.isKey("apPass")) return displayPrefs.getString("apPass", "");
  if (CARAVAN_AP_PASSWORD[0]) return String(CARAVAN_AP_PASSWORD);
  if (!erzeugt.length()) {
    char pw[appassword::LENGTH + 1];
    if (!appassword::generate([] { return esp_random(); }, pw, sizeof(pw))) return String("");
    erzeugt = pw;
    if (displayPrefs.putString("apPass", erzeugt) == 0)
      sysLog(LogLevel::Warn, "WIFI", "Zufallspasswort konnte nicht gespeichert werden");
    else
      sysLog(LogLevel::Info, "WIFI", "Erststart: eigenes AP-Passwort erzeugt");
  }
  return erzeugt;
}

// Ein leeres Passwortfeld bedeutet "unveraendert lassen", NICHT "offenes WLAN".
// Vorher fuehrte ein reines Umbenennen des AP (Passwortfeld bleibt leer, weil
// Browser es nicht vorbefuellen) dazu, dass der Access Point unverschluesselt
// neu startete. Ein offener AP ist jetzt nur noch ueber openNetwork=true
// erreichbar - eine ausdrueckliche, getrennte Entscheidung.
// Rueckgabe: 0 = ok, 1 = SSID ungueltig, 2 = Passwort zu kurz/lang,
//            3 = offener AP verlangt, aber nicht ausdruecklich bestaetigt.
int deviceSetApConfig(const char* ssid, const char* pass, bool passProvided, bool openNetwork) {
  if (!ssid) return 1;
  const size_t sl = strlen(ssid);
  if (sl < 1 || sl > 32) return 1;

  String newPass;
  if (openNetwork) {
    newPass = "";                                   // ausdruecklich offen gewuenscht
  } else if (passProvided && strlen(pass ? pass : "")) {
    const size_t pl = strlen(pass);
    if (pl < 8 || pl > 63) return 2;                // WPA2-Grenzen
    newPass = pass;
  } else {
    newPass = deviceApPassword();  // unveraendert uebernehmen
    if (newPass.length() && (newPass.length() < 8 || newPass.length() > 63)) return 2;
    if (!newPass.length()) return 3;                // bisher offen -> nur bewusst so lassen
  }

  displayPrefs.putString("apSsid", ssid);
  displayPrefs.putString("apPass", newPass);
  pendingApSsid = ssid;
  pendingApPass = newPass;
  apApplyAt = millis() + 700;  // erst Antwort senden lassen
  apApplyPending = true;
  sysLog(newPass.length() ? LogLevel::Info : LogLevel::Warn, "WIFI",
         "AP neu konfiguriert: %s", newPass.length() ? "verschluesselt" : "OFFEN (unverschluesselt)");
  return 0;
}

// --- Auto-Abdunkelung (Zeitfenster) ---------------------------------------
bool deviceLoadAutoDimOn() { return prefBool("dimAuto", false); }
int deviceLoadAutoDimStart() { return prefInt("dimStart", 22 * 60); }
int deviceLoadAutoDimEnd() { return prefInt("dimEnd", 7 * 60); }
int deviceLoadAutoDimNightPct() { return prefInt("dimNightPct", 20); }
void deviceSaveAutoDim(bool on, int startMin, int endMin, int nightPct) {
  displayPrefs.putBool("dimAuto", on);
  displayPrefs.putInt("dimStart", startMin);
  displayPrefs.putInt("dimEnd", endMin);
  displayPrefs.putInt("dimNightPct", nightPct);
}
// Sonnenstand-Modus: Vorgabe Mitteldeutschland (Index 1), 30 min Daemmerung.
bool deviceLoadDimSun() { return prefBool("dimSun", false); }
int deviceLoadDimOrt() { return prefInt("dimOrt", 1); }
int deviceLoadDimOffset() { return prefInt("dimOff", 30); }
static volatile uint32_t g_dimGeneration = 0;
uint32_t deviceDimGeneration() { return g_dimGeneration; }
void deviceDimChanged() { g_dimGeneration = g_dimGeneration + 1; }

void deviceSaveDimSun(bool sun, int ortIndex, int offsetMin) {
  displayPrefs.putBool("dimSun", sun);
  displayPrefs.putInt("dimOrt", ortIndex);
  displayPrefs.putInt("dimOff", offsetMin);
}

// --- Versionierte Konfiguration + Einrichtungs-Assistent -------------------
// Die Aktiv-Maske wird gecacht, weil sie in jedem UI-Takt (Status/Sichtbarkeit)
// gelesen wird; Schreibzugriffe gehen zusaetzlich nach NVS.
static uint16_t g_modulesMask = kAllModulesMask;

void deviceInitConfig() {
  const int stored = prefInt("cfgVer", 0);
  if (stored < DISPLAY_CONFIG_VERSION) {
    if (stored == 0) {
      // Migration unversioniert -> v1. Bereits benutzte Installationen (haben
      // schon Einstellungen) gelten als eingerichtet, damit der Wizard sie nicht
      // ueberfaellt. Fehlende Felder bekommen sichere Defaults; nichts wird geloescht.
      const bool hadConfig = displayPrefs.isKey("apSsid") || displayPrefs.isKey("sensorMac") ||
                             displayPrefs.isKey("brightness") || displayPrefs.isKey("energyPrice") ||
                             displayPrefs.isKey("extSsid");
      if (!displayPrefs.isKey("setupDone")) displayPrefs.putBool("setupDone", hadConfig);
      if (!displayPrefs.isKey("modules")) displayPrefs.putUInt("modules", kAllModulesMask);
      if (!displayPrefs.isKey("setupStep")) displayPrefs.putInt("setupStep", 0);
    }
    // Kuenftige Schemaaenderungen: hier weitere if(stored < N)-Bloecke ergaenzen,
    // die NUR neue Felder mit Defaults nachziehen (nie bestehende Werte kippen).
    displayPrefs.putInt("cfgVer", DISPLAY_CONFIG_VERSION);
    Serial.printf("Config migriert: v%d -> v%d\n", stored, DISPLAY_CONFIG_VERSION);
  }
  // Maske 0 ist eine GUELTIGE Auswahl: "alle optionalen Module aus". Vorher
  // wurde sie stillschweigend auf "alles an" zurueckgesetzt - der Nutzer konnte
  // also nicht alles abschalten, und beim naechsten Start liefen alle Abfragen
  // wieder. Ob je etwas gespeichert wurde, entscheidet der Schluessel, nicht
  // der Wert.
  g_modulesMask = displayPrefs.isKey("modules")
      ? static_cast<uint16_t>(displayPrefs.getUInt("modules", kAllModulesMask)) & kAllModulesMask
      : kAllModulesMask;
}

int deviceConfigVersion() { return prefInt("cfgVer", 0); }
bool deviceIsSetupComplete() { return prefBool("setupDone", false); }
void deviceSetSetupComplete(bool done) { displayPrefs.putBool("setupDone", done); }
int deviceSetupStep() { return prefInt("setupStep", 0); }
void deviceSetSetupStep(int step) { if (step < 0) step = 0; displayPrefs.putInt("setupStep", step); }
uint16_t deviceModulesMask() { return g_modulesMask; }
bool deviceSafeMode() { return safeMode; }

float deviceTripStartKwh() { return prefFloat("tripKwh", 0.0F); }
void deviceResetTrip() {
  Telemetry t = snapshotTelemetry();
  const time_t now = time(nullptr);
  const uint32_t at = now > 1700000000 ? static_cast<uint32_t>(now) : 0;
  displayPrefs.putFloat("tripKwh", t.shoreKwh);
  displayPrefs.putBool("tripActive", true);
  displayPrefs.putUInt("tripStartAt", at);
  displayPrefs.putUInt("tripStopAt", 0);
  t.shoreKwhTrip = 0;
  t.tripActive = true; t.tripStartEpoch = at; t.tripStopEpoch = 0;
  t.tripWaterL = 0; t.tripGasKg = 0; t.tripWaterKnown = false; t.tripGasKnown = false;
  g_vNeuBeginnen = true;   // der Sensortask setzt die Zaehler zurueck und merkt sich die Hoehe als Bezug
  publishTelemetry(t);
}
void deviceStopTrip() {
  Telemetry t = snapshotTelemetry();
  if (!t.tripActive) return;
  const time_t now = time(nullptr);
  const uint32_t at = now > 1700000000 ? static_cast<uint32_t>(now) : 0;
  displayPrefs.putFloat("tripStopKwh", t.shoreKwh);
  displayPrefs.putBool("tripActive", false);
  displayPrefs.putUInt("tripStopAt", at);
  t.tripActive = false; t.tripStopEpoch = at;
  publishTelemetry(t);
}

// Werkseinstellungen. Reihenfolge ist wichtig: ZUERST den Sensor beauftragen,
// solange die BLE-Verbindung noch steht - danach loeschen wir unsere eigenen
// Bindungen und koennten ihn nicht mehr erreichen. Der Sensor loescht seinen
// Speicher und startet selbst neu; eine Rueckmeldung gibt es nicht, weil die
// Verbindung dabei ohnehin abbricht.
void deviceFactoryReset() {
  sysLog(LogLevel::Warn, "SYS", "Werkseinstellungen werden hergestellt");
  if (sensorLink.connected()) {
    const uint8_t cmd[1] = {BLE_CMD_FACTORY_RESET};
    sensorLink.sendCommand(cmd, sizeof(cmd));
    delay(400);   // dem Sensor Zeit lassen, das Kommando zu verarbeiten
  } else {
    sysLog(LogLevel::Warn, "SYS",
           "Sensor nicht verbunden - er behaelt seine Einstellungen");
  }
  sysLogDrain(sdOnline);   // die beiden Meldungen noch wegschreiben
  displayPrefs.clear();
  displayPrefs.end();
  warnz::loeschen();
  ladest::loeschen();
  checkliste::loeschen();
  ir::loeschen(); klimast::loeschen();
  NimBLEDevice::deleteAllBonds();
  Serial.println("Werkseinstellungen hergestellt - Neustart");
  Serial.flush();
  delay(300);
  ESP.restart();
}
void deviceSetModulesMask(uint16_t mask) {
  mask &= kAllModulesMask;   // 0 bleibt zulaessig: alles abgeschaltet
  g_modulesMask = mask;
  displayPrefs.putUInt("modules", mask);
  // Maske an den Sensor schicken -> deaktivierte Module werden dort nicht mehr
  // abgefragt. Der Sensor persistiert sie ausserdem selbst (Fallback bei Reboot).
  const uint8_t cmd[3] = {BLE_CMD_SET_MODULES, (uint8_t)(mask & 0xFF), (uint8_t)(mask >> 8)};
  sensorLink.sendCommand(cmd, sizeof(cmd));
}

// --- Gas-Quelle -----------------------------------------------------------------
// "Aus" ist das abgeschaltete Gas-Modul; die gewaehlte Quelle (Waage/Mopeka)
// bleibt dabei gespeichert, damit sie beim Wiedereinschalten wieder gilt.
uint8_t deviceGasSource() {
  if (!moduleEnabled(g_modulesMask, Module::Gas)) return GAS_SRC_OFF;
  const int q = prefInt("gasSrc", GAS_SRC_HX711);
  return (q == GAS_SRC_MOPEKA || q == GAS_SRC_SENSO4S) ? static_cast<uint8_t>(q) : GAS_SRC_HX711;
}
uint8_t deviceGasReader() { return prefInt("gasRdr", 0) == 1 ? 1 : 0; }
bool deviceSetGasReader(uint8_t leser) {
  if (leser > 1) return false;
  displayPrefs.putInt("gasRdr", leser);
  gasLeser.reset();
  const uint8_t cmd[2] = {BLE_CMD_GAS_READER, leser};
  sensorLink.sendCommand(cmd, sizeof(cmd));   // ist der Sensor weg, folgt es beim naechsten Verbinden
  return true;
}
bool deviceSetGasSource(uint8_t quelle) {
  if (quelle > GAS_SRC_SENSO4S) return false;
  uint16_t mask = g_modulesMask;
  if (quelle == GAS_SRC_OFF) {
    mask &= static_cast<uint16_t>(~moduleBit(Module::Gas));
  } else {
    displayPrefs.putInt("gasSrc", quelle);
    mask |= moduleBit(Module::Gas);
  }
  deviceSetModulesMask(mask);   // speichert die Maske und schickt sie an den Sensor
  const uint8_t cmd[2] = {BLE_CMD_GAS_SOURCE, quelle};
  return sensorLink.sendCommand(cmd, sizeof(cmd));
}
// --- Flaschenprofile (5 und 11 kg) -----------------------------------------------
// Je Flaschengroesse merkt sich das Display die Hoehen leer/voll des Mopeka
// (Schluessel gpL5, gpV5, gpL11, gpV11). Ein Flaschenwechsel loescht damit die
// eingelernten Werte der anderen Flasche nicht. true = eingelernt, false = grobe
// Startwerte (GasProfil.h), die dann in leerMm/vollMm stehen.
bool deviceGasProfile(int kg, float& leerMm, float& vollMm) {
  if (gasprofil::groessenIndex(static_cast<float>(kg)) < 0) return false;
  char kl[8], kv[8];
  snprintf(kl, sizeof(kl), "gpL%d", kg); snprintf(kv, sizeof(kv), "gpV%d", kg);
  const gasprofil::Hoehen start = gasprofil::startwerte(kg);
  float l = start.leerMm, v = start.vollMm;
  bool gelernt = displayPrefs.isKey(kl) && displayPrefs.isKey(kv);
  if (gelernt) { l = prefFloat(kl, l); v = prefFloat(kv, v); }
  if (!gelernt || !gasprofil::brauchbar(l, v)) { l = start.leerMm; v = start.vollMm; gelernt = false; }
  leerMm = l; vollMm = v;
  return gelernt;
}
void deviceGasProfileSet(int kg, float leerMm, float vollMm) {
  if (gasprofil::groessenIndex(static_cast<float>(kg)) < 0 || !gasprofil::brauchbar(leerMm, vollMm)) return;
  char kl[8], kv[8];
  snprintf(kl, sizeof(kl), "gpL%d", kg); snprintf(kv, sizeof(kv), "gpV%d", kg);
  displayPrefs.putFloat(kl, leerMm); displayPrefs.putFloat(kv, vollMm);
}
bool deviceMopekaSave(float fuellKg, float leerMm, float vollMm) {
  if (!isfinite(fuellKg) || fuellKg < 0.5F || fuellKg > 100.0F) return false;
  if (!isfinite(leerMm) || !isfinite(vollMm) || leerMm < 0.0F || vollMm > 2000.0F) return false;
  const bool nullen = leerMm == 0.0F && vollMm == 0.0F;   // "nicht kalibriert"
  if (!nullen && !(vollMm > leerMm + 1.0F)) return false;
  uint8_t flasche[9]; flasche[0] = BLE_CMD_GAS_SET_BOTTLE;
  const float unveraendert = -1.0F;   // Tara der Waage nicht anfassen
  memcpy(flasche + 1, &unveraendert, 4); memcpy(flasche + 5, &fuellKg, 4);
  uint8_t hoehe[9]; hoehe[0] = BLE_CMD_MOPEKA_CONFIG;
  memcpy(hoehe + 1, &leerMm, 4); memcpy(hoehe + 5, &vollMm, 4);
  // Das Profil der gewaehlten Flasche merkt sich das Display selbst - auch dann, wenn
  // der Sensor gerade nicht erreichbar ist.
  const int idx = gasprofil::groessenIndex(fuellKg);
  if (!nullen && idx >= 0) deviceGasProfileSet(gasprofil::kKg[idx], leerMm, vollMm);
  // Auch lokal ablegen: liest das Display selbst mit, rechnet es mit diesen Werten.
  displayPrefs.putFloat("gkE", leerMm);
  displayPrefs.putFloat("gkV", vollMm);
  displayPrefs.putFloat("gkK", fuellKg);
  const bool a = sensorLink.sendCommand(flasche, sizeof(flasche));
  const bool b = sensorLink.sendCommand(hoehe, sizeof(hoehe));
  return (a && b) || deviceGasReader() == 1;   // Display liest: der Sensor braucht die Werte nicht
}
bool deviceSenso4sAction(uint8_t aktion, float leerKg, float gasKg, uint8_t modus) {
  if (aktion > 2) return false;
  if (deviceGasReader() == 1) return false;   // Lesen/Schreiben der Senso4s-Konfiguration geht nur ueber eine Verbindung der Sensorbox
  uint8_t cmd[11]; cmd[0] = BLE_CMD_SENSO4S_ACTION; cmd[1] = aktion;
  size_t laenge = 2;
  if (aktion == 1) {
    // Dieselben Grenzen wie am Sensor (Protokoll des Herstellers): Leergewicht 3..45 kg,
    // Gasmenge 0,5..30 kg, Modus 1..5. NAN faellt durch die Vergleiche.
    if (!(leerKg >= 3.0F && leerKg <= 45.0F && gasKg >= 0.5F && gasKg <= 30.0F && modus >= 1 && modus <= 5)) return false;
    memcpy(cmd + 2, &leerKg, 4); memcpy(cmd + 6, &gasKg, 4); cmd[10] = modus;
    laenge = 11;
  }
  return sensorLink.sendCommand(cmd, laenge);
}
bool deviceMopekaMark(bool voll) {
  if (deviceGasReader() == 1) {
    // Das Display hat die Hoehe selbst gehoert: lokal merken und dem Sensor die Werte nachreichen.
    float h;
    if (!gasLeser.mopekaHoehe(h)) return false;
    float l = prefFloat("gkE", 0.0F), v = prefFloat("gkV", 0.0F);
    if (voll) v = h; else l = h;
    displayPrefs.putFloat("gkE", l);
    displayPrefs.putFloat("gkV", v);
    const int idx = gasprofil::groessenIndex(prefFloat("gkK", 11.0F));
    if (idx >= 0 && gasprofil::brauchbar(l, v)) deviceGasProfileSet(gasprofil::kKg[idx], l, v);
    return true;
  }
  const uint8_t cmd[2] = {BLE_CMD_MOPEKA_MARK, static_cast<uint8_t>(voll ? 1 : 0)};
  const bool ok = sensorLink.sendCommand(cmd, sizeof(cmd));
  if (ok) {
    // Dieselbe Hoehe landet im Profil der Flasche, die gerade eingestellt ist.
    const Telemetry t = snapshotTelemetry();
    const int idx = gasprofil::groessenIndex(t.gasFillKg);
    if (idx >= 0 && (t.gasFlags & GAS_FLAG_VALID) && isfinite(t.gasHeightMm)) {
      const int kg = gasprofil::kKg[idx];
      float l = 0, v = 0;
      deviceGasProfile(kg, l, v);
      if ((t.gasFlags & GAS_FLAG_CALIBRATED) && gasprofil::brauchbar(t.gasEmptyMm, t.gasFullMm)) { l = t.gasEmptyMm; v = t.gasFullMm; }
      if (voll) v = t.gasHeightMm; else l = t.gasHeightMm;
      deviceGasProfileSet(kg, l, v);
    }
  }
  return ok;
}
void deviceLoadGasWarn(int& fuellstandPct, int& batteriePct) {
  fuellstandPct = prefInt("gasLow", 15);
  batteriePct = prefInt("gasBatt", 20);
}
int deviceActiveOrientation() { return boardDisplayAusrichtung(); }
int deviceSavedOrientation() {
  const int o = prefInt("orient", 0);
  return (o >= 0 && o <= 3) ? o : 0;
}
void deviceSetOrientation(int ausrichtung) {
  if (ausrichtung < 0 || ausrichtung > 3) return;
  displayPrefs.putInt("orient", ausrichtung);
}
int deviceLanguage() {
  const int l = prefInt("lang", 0);
  return (l >= 0 && l < LANG_COUNT) ? l : 0;
}
void deviceSetLanguage(int sprache) {
  if (sprache < 0 || sprache >= LANG_COUNT) return;
  displayPrefs.putInt("lang", sprache);
}
int deviceAwningLabel() { return prefInt("awnLbl", 0) == 1 ? 1 : 0; }
void deviceSetAwningLabel(int wahl) {
  if (wahl < 0 || wahl > 1) return;
  displayPrefs.putInt("awnLbl", wahl);
}
float deviceGasRate() {
  const float r = prefFloat("gasRate", 0.0F);
  return (isfinite(r) && r > 0.0F && r < 5.0F) ? r : 0.0F;
}
void deviceSetGasRate(float kgProTag) {
  if (isfinite(kgProTag) && kgProTag >= 0.0F && kgProTag < 5.0F) displayPrefs.putFloat("gasRate", kgProTag);
}
void deviceSaveGasWarn(int fuellstandPct, int batteriePct) {
  if (fuellstandPct < 0) fuellstandPct = 0;
  if (fuellstandPct > 90) fuellstandPct = 90;
  if (batteriePct < 0) batteriePct = 0;
  if (batteriePct > 90) batteriePct = 90;
  displayPrefs.putInt("gasLow", fuellstandPct);
  displayPrefs.putInt("gasBatt", batteriePct);
}

String deviceShellyHost() { return prefStr("shellyHost", SHELLY_HOST); }
bool deviceSetShellyHost(const char* host) {
  String h = host ? host : "";
  h.trim();
  if (h.length() > 40) return false;  // grobe Plausibilitaet (IP/Hostname)
  if (h.length() && ladest::istLadePlug(h.c_str())) return false;  // der Plug am Ladegeraet ist kein Landstromzaehler
  displayPrefs.putString("shellyHost", h);
  // shoreConfigured sofort spiegeln, damit der Status ohne Wartezeit stimmt.
  Telemetry n = snapshotTelemetry(); n.shoreConfigured = h.length() > 0; if (!n.shoreConfigured) n.shoreOnline = false; publishTelemetry(n);
  return true;
}

// Laeuft NUR im sensorTask (ueber serviceShellyScan). Blockiert dort bewusst.
String deviceDetectShelly(bool auchFeste) {
  const IPAddress ap = WiFi.softAPIP();
  const String base = String(ap[0]) + "." + ap[1] + "." + ap[2] + ".";
  // Von Hand angestossen auch .200 bis .210 (feste Adressen); die Suche nebenbei bleibt kurz.
  const int ende = auchFeste ? 210 : 12;
  for (int i = 2; i <= ende; i = (i == 12 ? 200 : i + 1)) {
    const String ip = base + i;
    if (ladest::istLadePlug(ip.c_str())) continue;
    HTTPClient http; http.setConnectTimeout(250); http.setTimeout(400);
    if (http.begin(String("http://") + ip + "/shelly")) {
      const int code = http.GET();
      if (code == 200) {
        const String b = http.getString();
        http.end();
        if (ladest::istLadePlug(b.c_str())) continue;
        if (b.indexOf("mac") >= 0 || b.indexOf("\"gen\"") >= 0 || b.indexOf("model") >= 0 || b.indexOf("type") >= 0) {
          deviceSetShellyHost(ip.c_str());
          sysLog(LogLevel::Info, "SHELLY", "Automatisch gefunden: %s", ip.c_str());
          return ip;
        }
      } else {
        http.end();
      }
    }
  }
  return String();
}

float deviceBatteryCapacityAh() { return prefFloat("battAh", 100.0F); }
void deviceSetBatteryCapacityAh(float ah) { if (ah < 1) ah = 1; if (ah > 2000) ah = 2000; displayPrefs.putFloat("battAh", ah); }
int deviceBatteryReservePct() { return prefInt("battRes", 20); }
void deviceSetBatteryReservePct(int pct) { if (pct < 0) pct = 0; if (pct > 80) pct = 80; displayPrefs.putInt("battRes", pct); }

int deviceVictronPrio() { return prefInt("vicPrio", 0); }
void deviceSetVictronPrio(int prio) {
  if (prio < 0 || prio > 2) prio = 0;
  displayPrefs.putInt("vicPrio", prio);
  const uint8_t cmd[2] = {BLE_CMD_SET_VICTRON_PRIO, (uint8_t)prio};
  sensorLink.sendCommand(cmd, sizeof(cmd));
}

void deviceGetDiag(DeviceDiag& d) {
  d.heapFree = ESP.getFreeHeap();
  d.heapMin = esp_get_minimum_free_heap_size();
  d.heapLargest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  d.heapTotal = ESP.getHeapSize();
  d.psramFree = ESP.getFreePsram();
  d.psramTotal = ESP.getPsramSize();
  // uxTaskGetStackHighWaterMark liefert auf ESP32 die minimale je freie Stackgroesse (Bytes).
  d.loopStackFree = (uint32_t)uxTaskGetStackHighWaterMark(nullptr);
  d.sensorStackFree = sensorTaskHandle ? (uint32_t)uxTaskGetStackHighWaterMark(sensorTaskHandle) : 0;
  d.uptimeS = millis() / 1000UL;
  d.cpuMhz = getCpuFrequencyMhz();
  d.staConnected = WiFi.status() == WL_CONNECTED;
  d.staRssi = d.staConnected ? WiFi.RSSI() : 0;
  d.sdOnline = sdOnline;
  // Zwischengespeichert (siehe g_sdFreeMb): die FAT hier zu scannen haette
  // jede Diagnoseabfrage um bis zu 237 ms verzoegert.
  d.sdFreeMb = sdOnline ? g_sdFreeMb : 0;
  d.sdTotalMb = sdOnline ? g_sdTotalMb : 0;
  // Interne Chip-Temperatur des ESP32-S3 (grober SoC-Sensor, kein Raumfuehler).
#if defined(CONFIG_IDF_TARGET_ESP32S3) || defined(ARDUINO_ARCH_ESP32)
  d.chipTempC = temperatureRead();
#else
  d.chipTempC = NAN;
#endif
}

// Die eigenstaendige Wasserwaage-Seite ist die Startseite. Die Konfigurationsseite ist unter /full erreichbar.
void serveLevel() {
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html; charset=utf-8", LEVEL_WEB_PAGE);
}
// Sprachdatei der Weboberflaeche: Woerterbuch (nur fuer die gewaehlte Sprache) + Uebersetzer.
// Deutsch liefert nur den Sprachcode, die Seiten bleiben dann unveraendert.
#include "WebI18nData.inc"
static void jsEscapeInto(String& out, const char* s) {
  for (; *s; ++s) {
    const unsigned char ch = (unsigned char)*s;
    if (ch == '"' || ch == '\\') { out += '\\'; out += (char)ch; }
    else if (ch == '\n') out += "\\n";
    else if (ch < 0x20) out += ' ';
    else out += (char)ch;
  }
}
void serveI18nJs() {
  const int lang = deviceLanguage();
  static const char* const kCode[LANG_COUNT] = {"de", "en", "nl"};
  String js;
  js.reserve(lang == LANG_DE ? 3072 : 36000);
  js += "window.SC_LANG=\""; js += kCode[lang]; js += "\";";
  js += "document.documentElement.lang=window.SC_LANG;";   // Screenreader: Seitensprache = gewaehlte Sprache
  if (deviceAwningLabel() == 1) js += "window.SC_AWN=1;";   // zweiter Fuehler heisst "Vorzelt" statt "Innen 2"
  if (lang != LANG_DE) {
    js += "window.SC_DICT={";
    for (size_t i = 0; i < sizeof(kWebDict) / sizeof(kWebDict[0]); ++i) {
      js += '"'; jsEscapeInto(js, kWebDict[i][0]); js += "\":\""; jsEscapeInto(js, kWebDict[i][lang]); js += "\",";
    }
    js += "};window.SC_FRAG=[";
    for (size_t i = 0; i < sizeof(kWebFrag) / sizeof(kWebFrag[0]); ++i) {
      js += "[\""; jsEscapeInto(js, kWebFrag[i][0]); js += "\",\""; jsEscapeInto(js, kWebFrag[i][lang]); js += "\"],";
    }
    js += "];";
  }
  js += FPSTR(WEB_I18N_CLIENT);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/javascript; charset=utf-8", js);
}
// Neue, schlanke Konfigurationsseite (reine Einstellungen, aktuelle API).
void serveConfig() {
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html; charset=utf-8", CONFIG_WEB_PAGE);
}

// Waehrend Upload und Display-Schreiben blockiert loop() in handleClient()/otaApplyDisplay().
// Damit die Vollbildanzeige Fortschritt zeigt und der Touch lebt, wird die Oberflaeche
// hier im Abstand von ~250 ms bedient (derselbe Task wie loop(), also gefahrlos).
void otaServiceUi() {
  static uint32_t last = 0;
  if (!displayOnline || millis() - last < 250) return;
  last = millis();
  ui.updateOta();
  board.service();
}

// Prueft ein Teilpaket innerhalb der Datei: Kopf, Signatur, Laenge und Pruefsumme des Images.
static bool otaCheckRegion(File& file, uint32_t offset, uint32_t length, const char target[4],
                           uint32_t maxImage, OtaHeader& header) {
  if (length < sizeof(header) || !file.seek(offset) ||
      file.readBytes(reinterpret_cast<char*>(&header), sizeof(header)) != sizeof(header) ||
      !otaHeaderValid(header, target, maxImage) || length != sizeof(header) + header.imageSize)
    return false;
  OtaDigest digest;
  if (!digest.begin()) return false;
  uint8_t buffer[1024];
  uint32_t remaining = header.imageSize;
  while (remaining) {
    const size_t wanted = std::min<size_t>(sizeof(buffer), remaining);
    if (file.read(buffer, wanted) != wanted || !digest.add(buffer, wanted)) return false;
    remaining -= wanted;
    otaServiceUi();
    delay(1);
  }
  return digest.matches(header.imageSha256);
}

// Kopiert einen Abschnitt der Datei in eine neue Datei.
static bool otaCopyRegion(File& from, uint32_t offset, uint32_t length, const char* path) {
  LittleFS.remove(path);
  File to = LittleFS.open(path, FILE_WRITE);
  if (!to || !from.seek(offset)) { if (to) to.close(); return false; }
  uint8_t buffer[2048];
  uint32_t remaining = length;
  while (remaining) {
    const size_t wanted = std::min<size_t>(sizeof(buffer), remaining);
    if (from.read(buffer, wanted) != wanted || to.write(buffer, wanted) != wanted) { to.close(); LittleFS.remove(path); return false; }
    remaining -= wanted;
    otaServiceUi();
    delay(1);
  }
  to.close();
  return true;
}

// Prueft ein Sammelpaket (beide Teilpakete) und zerlegt es. Bei Erfolg liegen das Sensor- und das
// Display-Paket als eigene Dateien bereit und das Sammelpaket ist geloescht. `sensorHeader` ist
// der Kopf des Sensor-Pakets (der erste Schritt).
static bool otaPrepareBundle(File& file, OtaHeader& sensorHeader, const char*& fehler) {
  OtaBundleHeader bundle;
  fehler = "Sammelpaket ungueltig";
  if (!file.seek(0) || file.readBytes(reinterpret_cast<char*>(&bundle), sizeof(bundle)) != sizeof(bundle) ||
      !otaBundleSizesValid(bundle, file.size(), sizeof(OtaHeader), kOtaSensorMax, kOtaDisplayMax))
    return false;
  OtaHeader displayHeader;
  const uint32_t sensorAt = sizeof(bundle), displayAt = sizeof(bundle) + bundle.sensorBytes;
  fehler = "Signatur oder Pruefsumme ungueltig";
  if (!otaCheckRegion(file, sensorAt, bundle.sensorBytes, "SENS", kOtaSensorMax, sensorHeader) ||
      !otaCheckRegion(file, displayAt, bundle.displayBytes, "DISP", kOtaDisplayMax, displayHeader))
    return false;
  const uint64_t frei = LittleFS.totalBytes() - LittleFS.usedBytes();
  fehler = "Zu wenig Speicher fuer das Sammelpaket";
  if (frei < static_cast<uint64_t>(bundle.sensorBytes) + bundle.displayBytes + 65536) return false;
  fehler = "Sammelpaket konnte nicht zerlegt werden";
  if (!otaCopyRegion(file, sensorAt, bundle.sensorBytes, kOtaStageSensor) ||
      !otaCopyRegion(file, displayAt, bundle.displayBytes, kOtaStageDisplay)) {
    LittleFS.remove(kOtaStageSensor); LittleFS.remove(kOtaStageDisplay);
    return false;
  }
  otaDisplayImageSize = displayHeader.imageSize;
  return true;
}

bool otaCheckStaged(OtaHeader& header) {
  if (!otaFsReady) return false;
  File file = LittleFS.open(kOtaStage, FILE_READ);
  if (!file) return false;
  const bool headRead = file.readBytes(reinterpret_cast<char*>(&header), sizeof(header)) == sizeof(header);
  const bool targetOk = headRead &&
      (otaHeaderValid(header, "DISP", 0x300000) || otaHeaderValid(header, "SENS", 0x1E0000));
  if (!targetOk || file.size() != sizeof(header) + header.imageSize) { file.close(); return false; }
  OtaDigest digest;
  if (!digest.begin()) { file.close(); return false; }
  uint8_t buffer[1024];
  uint32_t remaining = header.imageSize;
  while (remaining) {
    const size_t wanted = std::min<size_t>(sizeof(buffer), remaining);
    if (file.read(buffer, wanted) != wanted || !digest.add(buffer, wanted)) {
      file.close(); return false;
    }
    remaining -= wanted;
    otaServiceUi();
    delay(1);
  }
  file.close();
  return digest.matches(header.imageSha256);
}

void otaUploadHandler() {
  HTTPUpload& upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    otaUploadAllowed = false;
    otaUploadComplete = false;
    otaUploadBytes = 0;
    // Jede Ablehnung nennt ihren Grund (Antwort an den Browser und Systemlog). Frueher
    // kam bei fuenf verschiedenen Ursachen dieselbe Meldung - "klappt nicht immer" war so
    // nicht auseinanderzuhalten.
    otaRefuseReason = nullptr;
    if (otaPhase == 2 || otaPhase == 3)            otaRefuseReason = "ein anderes Update laeuft noch";
    else if (!otaFsReady)                          otaRefuseReason = "Dateisystem nicht verfuegbar";
    else if (!deviceFirmwareUpdateArmed())         otaRefuseReason = "Update am Display nicht freigegeben oder die 15 Minuten sind abgelaufen";
    else if (!deviceWebPasswordSet())              otaRefuseReason = "Konfigurationspasswort am Display fehlt";
    else if (!clientIsOnAp())                      otaRefuseReason = "Upload nur ueber das Caravan-WLAN moeglich";
    if (!otaRefuseReason) {
      const String origin = server.header("Origin");
      if (!originAllowed(origin.c_str(), WiFi.softAPIP().toString().c_str())) otaRefuseReason = "fremder Origin";
    }
    // WebServer ruft den Upload-Callback VOR der allgemeinen Middleware auf.
    if (!otaRefuseReason && !webAuthOk())          otaRefuseReason = "Anmeldung fehlgeschlagen";
    if (!otaRefuseReason) {
      LittleFS.remove(kOtaStage); LittleFS.remove(kOtaStageSensor); LittleFS.remove(kOtaStageDisplay);
      otaSensorPath = kOtaStage; otaDisplayPath = kOtaStage; otaThenDisplay = false;
      otaUploadFile = LittleFS.open(kOtaStage, FILE_WRITE);
      if (!otaUploadFile)                          otaRefuseReason = "Speicher nicht beschreibbar";
    }
    if (otaRefuseReason) {
      sysLog(LogLevel::Warn, "OTA", "Upload abgelehnt: %s", otaRefuseReason);
      return;
    }
    otaUploadAllowed = true;
    otaPhase = 1;
    otaMessage = "Datei wird empfangen";
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (!otaUploadAllowed) return;
    if (otaUploadBytes + upload.currentSize > kOtaUploadMax ||
        otaUploadFile.write(upload.buf, upload.currentSize) != upload.currentSize) {
      otaUploadAllowed = false;
      otaUploadFile.close();
      LittleFS.remove(kOtaStage);
      otaPhase = 5;
      otaMessage = "Upload zu gross oder Speicherfehler";
      return;
    }
    otaUploadBytes += upload.currentSize;
    otaProgress = otaUploadBytes;
    otaServiceUi();
  } else if (upload.status == UPLOAD_FILE_END) {
    if (!otaUploadAllowed) return;
    otaUploadFile.close();
    otaUploadComplete = true;
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    otaUploadAllowed = false;
    otaUploadFile.close();
    LittleFS.remove(kOtaStage);
    otaPhase = 5;
    otaMessage = "Upload abgebrochen";
  }
}

void otaProgressSensor(uint32_t sent, uint32_t total) {
  otaProgress = sent;
  otaTotal = total;
}

void otaApplyDisplay() {
  otaDisplayPending = false;
  otaPhase = 3;
  otaMessage = "Display wird geschrieben";
  OtaHeader header;
  File file = LittleFS.open(otaDisplayPath, FILE_READ);
  if (!file || file.readBytes(reinterpret_cast<char*>(&header), sizeof(header)) != sizeof(header) ||
      !otaHeaderValid(header, "DISP", kOtaDisplayMax) ||
      file.size() != sizeof(header) + header.imageSize) {
    otaPhase = 5; otaMessage = "Paket ungueltig"; file.close(); return;
  }
  OtaDigest digest;
  if (!digest.begin() || !Update.begin(header.imageSize, U_FLASH)) {
    otaPhase = 5; otaMessage = "Kein freier App-Slot"; file.close(); return;
  }
  uint8_t buffer[2048];
  uint32_t written = 0;
  while (written < header.imageSize) {
    const size_t wanted = std::min<size_t>(sizeof(buffer), header.imageSize - written);
    if (file.read(buffer, wanted) != wanted || !digest.add(buffer, wanted) ||
        (written == 0 && (wanted < 14 || buffer[0] != 0xE9 || buffer[12] != 9 || buffer[13] != 0)) ||
        Update.write(buffer, wanted) != wanted) {
      Update.abort(); file.close(); otaPhase = 5; otaMessage = "Flash-Schreibfehler"; return;
    }
    written += wanted;
    otaProgress = written;
    otaServiceUi();
    delay(1);
  }
  file.close();
  if (!digest.matches(header.imageSha256)) {
    Update.abort(); otaPhase = 5; otaMessage = "Pruefsumme falsch"; return;
  }
  if (!Update.end()) { otaPhase = 5; otaMessage = "Image abgelehnt"; return; }
  otaPhase = 4;
  otaMessage = "Display startet neu";
  LittleFS.remove(otaDisplayPath);
  delay(1500);
  ESP.restart();
}

// Diese Header muss der WebServer mitschneiden, sonst sind sie im Handler leer.
static const char* kCollectedHeaders[] = {"Authorization", "Origin", "Cookie", "X-Phone", "X-Phone-Auth"};

String warnSettingsJson() {
  const warnz::Einstellungen& e = warnz::einstellungen();
  StaticJsonDocument<256> doc;
  doc["tank_outside"] = e.tankAussen;
  doc["frost_hint_c"] = e.frostHinweisC;
  doc["frost_warn_c"] = e.frostWarnungC;
  doc["frost_alarm_c"] = e.frostAlarmC;
  doc["shore_fuse_a"] = e.absicherungA;
  doc["off_grid"] = e.autark;
  String out; serializeJson(doc, out); return out;
}

void beginWeb() {
  // Zugriffsschutz zentral als Middleware: sie laeuft VOR dem Routing und damit
  // fuer jede Anfrage, auch fuer Pfade ohne eigenen Handler. Eine einzige Stelle
  // statt einer Huelle um jeden der ~35 Handler - dort haette ein vergessener
  // Handler still ein Loch hinterlassen.
  server.collectHeaders(kCollectedHeaders, sizeof(kCollectedHeaders) / sizeof(kCollectedHeaders[0]));
  server.addMiddleware([](WebServer& srv, Middleware::Callback next) -> bool {
    // Nur Clients am eigenen AP erhalten Webdaten. Die STA-Verbindung dient
    // ausgehenden Abrufen (NTP/Shelly), nicht als zweiter Webzugang.
    // Ausnahme: das Handy ueber Bluetooth. Der BLE-Tunnel ruft den Server von 127.0.0.1 aus auf und
    // weist sich mit einem Laufzeitschluessel aus, den nur das Display kennt (siehe PhoneBle.cpp).
    const bool vomHandy = phoneble::isInternal(srv);
    if (!vomHandy && !clientIsOnAp()) {
      srv.send(403, "application/json",
               "{\"error\":\"Webzugriff nur ueber den Caravan-WLAN-Zugang\"}");
      return true;
    }
    if (!needsAuth(srv.uri())) return next();        // Anzeige
    // Ein am Display gekoppeltes und angemeldetes Handy braucht kein Webpasswort: die Kopplung
    // selbst verlangt den Code am Display, also koerperlichen Zugriff.
    if (vomHandy && phoneble::isInternalAuthed(srv)) return next();

    // Der AP ist immer erreichbar. Ohne lokal gesetztes Passwort bleiben die
    // Einstellungen gesperrt; nur bei ausgefallener Anzeige ist der bisherige
    // Rettungsweg ueber das WPA2-geschuetzte WLAN weiterhin offen.
    if (!deviceWebPasswordSet() && displayOnline) {
      srv.send(403, "application/json",
               "{\"error\":\"Konfigurationspasswort zuerst am Display setzen\"}");
      return true;
    }

    // 2) CSRF-Schutz: HTTP-Basic haengt am Browser, deshalb duerfen fremde
    //    Seiten keine aendernden Anfragen ausloesen koennen. Ein gesetzter
    //    Origin muss zu uns gehoeren; JSON-Rumpf verlangen wir ohnehin, was
    //    einfache Cross-Origin-Formulare ausschliesst.
    const HTTPMethod m = srv.method();
    if (m == HTTP_POST || m == HTTP_PUT || m == HTTP_DELETE) {
      const String origin = srv.header("Origin");
      if (!originAllowed(origin.c_str(), WiFi.softAPIP().toString().c_str())) {
        srv.send(403, "application/json", "{\"error\":\"fremder Origin\"}");
        return true;
      }
    }

    // 3) Anmeldung
    if (webAuthOk()) return next();
    // Kein "WWW-Authenticate": das loeste den Browser-Dialog aus, der im Portal-
    // Fenster fehlt. Die Seite bekommt stattdessen die Anmeldeseite, die API ein 401.
    if (static_cast<int32_t>(millis() - g_authBlockedUntil) < 0) {
      srv.send(429, "application/json", "{\"error\":\"Zu viele Fehlversuche, bitte kurz warten\"}");
      return true;
    }
    if (srv.method() == HTTP_GET && (srv.uri() == "/konfig" || srv.uri() == "/full")) {
      srv.sendHeader("Cache-Control", "no-store");
      srv.send_P(200, "text/html; charset=utf-8", LOGIN_PAGE);
      return true;
    }
    srv.send(401, "application/json", "{\"error\":\"Anmeldung erforderlich\"}");
    return true;                                     // Anfrage hier beantwortet
  });
  server.on("/api/login", HTTP_POST, [] {
    const String origin = server.header("Origin");
    if (!originAllowed(origin.c_str(), WiFi.softAPIP().toString().c_str())) {
      server.send(403, "application/json", "{\"error\":\"fremder Origin\"}"); return;
    }
    if (!deviceWebPasswordSet()) {
      server.send(403, "application/json", "{\"error\":\"Konfigurationspasswort zuerst am Display setzen\"}"); return;
    }
    if (static_cast<int32_t>(millis() - g_authBlockedUntil) < 0) {
      server.send(429, "application/json", "{\"error\":\"Zu viele Fehlversuche, bitte kurz warten\"}"); return;
    }
    StaticJsonDocument<192> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc["password"].is<const char*>()) {
      server.send(400, "application/json", "{\"error\":\"Passwort fehlt\"}"); return;
    }
    const String pw = doc["password"].as<String>();
    if (!hashEquals(hashPassword(g_webSalt, pw), g_webHash)) {
      noteAuthFailure();
      server.send(401, "application/json", "{\"error\":\"Passwort falsch\"}"); return;
    }
    g_authFails = 0;
    server.sendHeader("Set-Cookie", "sc=" + sessionCreate() + "; Path=/; HttpOnly; SameSite=Strict; Max-Age=1800");
    server.send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/ota/status", HTTP_GET, [] {
    StaticJsonDocument<384> doc;
    doc["phase"] = otaPhase;
    doc["progress"] = otaProgress;
    doc["total"] = otaTotal;
    doc["message"] = otaMessage;
    doc["ble_sent"] = sensorLink.otaSent();
    doc["sensor_received"] = sensorLink.otaSensorReceived();
    doc["sensor_error"] = sensorLink.otaSensorError();
    String out; serializeJson(doc, out);
    server.send(200, "application/json", out);
  });
  server.on("/api/ota/upload", HTTP_POST, [] {
    if (!deviceWebPasswordSet() || !deviceFirmwareUpdateArmed() ||
        !otaUploadAllowed || !otaUploadComplete) {
      if (otaUploadComplete) { LittleFS.remove(kOtaStage); otaPhase = 5; }
      String antwort = "{\"error\":\"Upload abgelehnt";
      if (otaRefuseReason) { antwort += ": "; antwort += otaRefuseReason; }
      else if (!otaUploadComplete) antwort += ": Datei kam nicht vollstaendig an (Verbindung abgebrochen?)";
      antwort += "\"}";
      server.send(403, "application/json", antwort);
      return;
    }
    OtaHeader header;
    // Sammelpaket (SCB1) oder Einzelpaket (SCU1)? Die ersten vier Byte entscheiden.
    char kennung[4] = {};
    { File f = LittleFS.open(kOtaStage, FILE_READ);
      if (f) { f.readBytes(kennung, 4); f.close(); } }
    const bool bundle = otaIsBundle(kennung);
    if (bundle) {
      const char* fehler = nullptr;
      File f = LittleFS.open(kOtaStage, FILE_READ);
      const bool ok = f && otaPrepareBundle(f, header, fehler);
      if (f) f.close();
      LittleFS.remove(kOtaStage);   // das Sammelpaket wird nicht mehr gebraucht (Teile liegen bereit)
      if (!ok) {
        otaPhase = 5; otaMessage = fehler ? fehler : "Sammelpaket ungueltig";
        String antwort = "{\"error\":\""; antwort += otaMessage; antwort += "\"}";
        server.send(422, "application/json", antwort);
        return;
      }
      otaSensorPath = kOtaStageSensor; otaDisplayPath = kOtaStageDisplay;
    } else if (!otaCheckStaged(header)) {
      LittleFS.remove(kOtaStage);
      otaPhase = 5; otaMessage = "Signatur oder Pruefsumme ungueltig";
      server.send(422, "application/json", "{\"error\":\"Signatur oder Pruefsumme ungueltig\"}");
      return;
    }
    const bool sensor = bundle || memcmp(header.target, "SENS", 4) == 0;
    if (sensor && (!sensorLink.connected() || !sensorLink.encrypted() || safeMode)) {
      LittleFS.remove(kOtaStage); LittleFS.remove(kOtaStageSensor); LittleFS.remove(kOtaStageDisplay);
      otaSensorPath = kOtaStage; otaDisplayPath = kOtaStage;
      otaPhase = 5; otaMessage = "Sensor nicht sicher verbunden";
      server.send(503, "application/json", "{\"error\":\"Sensor nicht sicher verbunden\"}");
      return;
    }
    otaPhase = 2;
    otaArmedUntil = 0;  // eine lokale Freigabe erlaubt genau ein Update
    otaProgress = 0;
    otaTotal = header.imageSize;
    otaMessage = bundle ? "Sensor-Update wartet auf BLE, danach das Display"
               : sensor ? "Sensor-Update wartet auf BLE" : "Display-Update vorbereitet";
    otaTargetSensor = sensor;
    otaThenDisplay = bundle;
    if (sensor) otaSensorPending = true;
    else { otaDisplayPending = true; otaDisplayStartAt = millis() + 1200; }
    server.send(202, "application/json", bundle ? "{\"target\":\"both\"}" : sensor ? "{\"target\":\"sensor\"}" : "{\"target\":\"display\"}");
  }, otaUploadHandler);
  server.on("/", HTTP_GET, serveLevel);
  server.on("/waage", HTTP_GET, serveLevel);
  server.on("/i18n.js", HTTP_GET, serveI18nJs);
  server.on("/full", HTTP_GET, serveConfig);    // neue Konfigurationsseite
  server.on("/konfig", HTTP_GET, serveConfig);
  // Canva-Wohnwagen-Illustrationen (JPG aus dem Flash), lange cachebar.
  server.on("/van-side.jpg", HTTP_GET, [] {
    server.sendHeader("Cache-Control", "max-age=31536000");
    server.send_P(200, "image/jpeg", (PGM_P)VAN_SIDE_JPG, VAN_SIDE_JPG_LEN);
  });
  server.on("/van-rear.jpg", HTTP_GET, [] {
    server.sendHeader("Cache-Control", "max-age=31536000");
    server.send_P(200, "image/jpeg", (PGM_P)VAN_REAR_JPG, VAN_REAR_JPG_LEN);
  });
  // Display-Uhr per Handy stellen (falls kein WLAN/NTP). Body: {"epoch":<UTC-Sekunden>}.
  server.on("/api/time", HTTP_PUT, [] {
    if (!clientIsOnAp() && !phoneble::isInternal(server)) {   // Caravan-WLAN oder gekoppeltes Handy ueber Bluetooth
      server.send(403, "application/json", "{\"error\":\"Uhrzeit nur ueber Caravan-WLAN setzen\"}");
      return;
    }
    StaticJsonDocument<96> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("epoch")) {
      server.send(400, "application/json", "{\"error\":\"epoch required\"}"); return;
    }
    const long long epoch = doc["epoch"].as<long long>();
    if (epoch < 1700000000LL) { server.send(422, "application/json", "{\"error\":\"implausible\"}"); return; }
    struct timeval tv; tv.tv_sec = (time_t)epoch; tv.tv_usec = 0;
    settimeofday(&tv, nullptr);  // TZ ist per configTzTime gesetzt -> lokale Anzeige stimmt
    sysLog(LogLevel::Info, "TIME", "Uhr per Handy gestellt");
    server.send(200, "application/json", "{\"ok\":true}");
  });
  // --- Gesammelte Konfiguration fuer die neue Konfig-Seite ---
  server.on("/api/config", HTTP_GET, [] {
    const Telemetry t = snapshotTelemetry();
    StaticJsonDocument<1024> doc;
    doc["ap_ssid"] = deviceApSsid();
    doc["shelly_host"] = deviceShellyHost();
    doc["energy_price"] = t.energyPricePerKwh;
    doc["brightness"] = deviceLoadBrightness();
    doc["lang"] = deviceLanguage();
    doc["awning_label"] = deviceAwningLabel();
    doc["demo"] = t.simulation;
    doc["modules_mask"] = deviceModulesMask();
    doc["inside_mode"] = deviceInnenModus();         // 0 nur Sensor-Box, 1 Mittelwert, 2 nur Display-Sensor
    doc["inside_variant"] = deviceInnenVariante();   // zuletzt gewaehlte Variante (1 oder 2)
    doc["victron_prio"] = deviceVictronPrio();
    doc["battery_capacity_ah"] = deviceBatteryCapacityAh();
    doc["battery_reserve_pct"] = deviceBatteryReservePct();
    doc["sensor_mac"] = deviceSelectedSensor();
    doc["tank_capacity_l"] = t.tankCapacityL;
    doc["tank_empty_mm"] = t.tankEmptyMm;
    doc["tank_full_mm"] = t.tankFullMm;
    doc["vehicle_length_mm"] = t.vehicleLengthMm;
    doc["vehicle_width_mm"] = t.vehicleWidthMm;
    doc["gas_known"] = (t.gasKgKnown || t.gasKnown);
    {
      static const char* kQuelle[] = {"off", "hx711", "mopeka", "senso4s"};
      doc["gas_source"] = kQuelle[deviceGasSource()];
    }
    doc["setup_complete"] = deviceIsSetupComplete();
    doc["auth_enabled"] = deviceWebPasswordSet();   // Passwortschutz aktiv?
    String out; serializeJson(doc, out); server.send(200, "application/json", out);
  });
  // Der Passwortschutz wird bewusst NICHT ueber das Netz gesetzt, sondern nur
  // lokal am Touchdisplay (Einstellungen > Sicherheit und im Einrichtungs-
  // Assistenten). Damit wandert kein Passwort ueber unverschluesseltes HTTP
  // und der Schutz laesst sich nicht aus der Ferne abschalten.
  server.on("/api/config/modules", HTTP_PUT, [] {
    StaticJsonDocument<96> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("mask")) { server.send(400, "application/json", "{\"error\":\"mask required\"}"); return; }
    deviceSetModulesMask((uint16_t)(doc["mask"].as<unsigned>())); server.send(200, "application/json", "{\"ok\":true}");
  });
  // Sensor am Display (BME280/BMP280): 0 aus, 1 Mittelwert mit der Sensor-Box, 2 nur Display-Sensor.
  server.on("/api/config/inside", HTTP_PUT, [] {
    StaticJsonDocument<64> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("mode")) { server.send(400, "application/json", "{\"error\":\"mode required\"}"); return; }
    const int mode = doc["mode"].as<int>();
    if (mode < 0 || mode >= innen::ModusAnzahl) { server.send(400, "application/json", "{\"error\":\"mode out of range\"}"); return; }
    deviceSetInnenModus(mode);
    server.send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/config/battery", HTTP_PUT, [] {
    StaticJsonDocument<64> doc;
    if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "application/json", "{\"error\":\"bad json\"}"); return; }
    if (doc.containsKey("capacity_ah")) deviceSetBatteryCapacityAh(doc["capacity_ah"].as<float>());
    if (doc.containsKey("reserve_pct")) deviceSetBatteryReservePct(doc["reserve_pct"].as<int>());
    server.send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/config/victron_prio", HTTP_PUT, [] {
    StaticJsonDocument<64> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("prio")) { server.send(400, "application/json", "{\"error\":\"prio required\"}"); return; }
    deviceSetVictronPrio(doc["prio"].as<int>()); server.send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/config/brightness", HTTP_PUT, [] {
    StaticJsonDocument<64> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("value")) { server.send(400, "application/json", "{\"error\":\"value required\"}"); return; }
    int v = doc["value"].as<int>(); if (v < 6) v = 6; if (v > 100) v = 100;
    deviceSetBacklight(v); deviceSaveDisplay(v, deviceLoadNight()); deviceDimChanged(); server.send(200, "application/json", "{\"ok\":true}");
  });
  // Hoehe ueber dem Meer fuer die Wetteranzeige: {"meters":420} oder {"meters":null} zum Loeschen.
  server.on("/api/config/altitude", HTTP_GET, [] {
    StaticJsonDocument<64> doc;
    const int h = deviceHoeheM();
    if (h == wetter::kHoeheUnbekannt) doc["meters"] = nullptr; else doc["meters"] = h;
    String out; serializeJson(doc, out); server.send(200, "application/json", out);
  });
  server.on("/api/config/altitude", HTTP_PUT, [] {
    StaticJsonDocument<64> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("meters")) { server.send(400, "application/json", "{\"error\":\"meters required\"}"); return; }
    int m = wetter::kHoeheUnbekannt;
    if (!doc["meters"].isNull()) {
      if (!doc["meters"].is<int>()) { server.send(422, "application/json", "{\"error\":\"meters must be a whole number or null\"}"); return; }
      m = doc["meters"].as<int>();
    }
    if (!deviceSetHoeheM(m)) { server.send(422, "application/json", "{\"error\":\"meters out of range\"}"); return; }
    server.send(200, "application/json", "{\"ok\":true}");
  });
  // Helligkeit und automatisches Abdunkeln (feste Zeiten oder Sonnenstand). Alle Felder einzeln moeglich.
  server.on("/api/config/dimming", HTTP_GET, [] {
    StaticJsonDocument<256> doc;
    doc["brightness"] = deviceLoadBrightness();
    doc["auto"] = deviceLoadAutoDimOn();
    doc["start_min"] = deviceLoadAutoDimStart();
    doc["end_min"] = deviceLoadAutoDimEnd();
    doc["night_pct"] = deviceLoadAutoDimNightPct();
    doc["sun"] = deviceLoadDimSun();
    doc["place"] = deviceLoadDimOrt();
    doc["offset_min"] = deviceLoadDimOffset();
    String out; serializeJson(doc, out); server.send(200, "application/json", out);
  });
  server.on("/api/config/dimming", HTTP_PUT, [] {
    StaticJsonDocument<256> doc;
    if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "application/json", "{\"error\":\"bad json\"}"); return; }
    bool on = deviceLoadAutoDimOn(); int start = deviceLoadAutoDimStart(), end = deviceLoadAutoDimEnd(), pct = deviceLoadAutoDimNightPct();
    bool sun = deviceLoadDimSun(); int place = deviceLoadDimOrt(), off = deviceLoadDimOffset();
    auto bad = [](const char* msg) { server.send(422, "application/json", String("{\"error\":\"") + msg + "\"}"); };
    if (doc.containsKey("auto")) on = doc["auto"].as<bool>();
    if (doc.containsKey("start_min")) { start = doc["start_min"].as<int>(); if (start < 0 || start > 1439) { bad("start_min 0-1439"); return; } start = start / 30 * 30; }
    if (doc.containsKey("end_min")) { end = doc["end_min"].as<int>(); if (end < 0 || end > 1439) { bad("end_min 0-1439"); return; } end = end / 30 * 30; }
    if (doc.containsKey("night_pct")) { pct = doc["night_pct"].as<int>(); if (pct < 10 || pct > 60) { bad("night_pct 10-60"); return; } pct = pct / 10 * 10; }
    if (doc.containsKey("sun")) sun = doc["sun"].as<bool>();
    if (doc.containsKey("place")) { place = doc["place"].as<int>(); if (place < 0 || place >= sonnenstand::kOrtAnzahl) { bad("place unknown"); return; } }
    if (doc.containsKey("offset_min")) { off = doc["offset_min"].as<int>(); if (off < 0 || off > 60) { bad("offset_min 0-60"); return; } off = off / 15 * 15; }
    if (doc.containsKey("brightness")) {
      int v = doc["brightness"].as<int>(); if (v < 6) v = 6; if (v > 100) v = 100;
      deviceSetBacklight(v); deviceSaveDisplay(v, deviceLoadNight());
    }
    deviceSaveAutoDim(on, start, end, pct);
    deviceSaveDimSun(sun, place, off);
    deviceDimChanged();
    server.send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/config/language", HTTP_PUT, [] {
    StaticJsonDocument<64> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("value")) { server.send(400, "application/json", "{\"error\":\"value required\"}"); return; }
    const int v = doc["value"].as<int>();
    if (v < 0 || v >= LANG_COUNT) { server.send(400, "application/json", "{\"error\":\"unknown language\"}"); return; }
    const bool changed = v != deviceLanguage();
    deviceSetLanguage(v);
    server.send(200, "application/json", "{\"ok\":true}");
    if (changed) deviceRequestRestart(1800);   // das Display baut seine Texte beim Start auf
  });
  server.on("/api/config/awning_label", HTTP_PUT, [] {
    StaticJsonDocument<64> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("value")) { server.send(400, "application/json", "{\"error\":\"value required\"}"); return; }
    const int v = doc["value"].as<int>();
    if (v < 0 || v > 1) { server.send(400, "application/json", "{\"error\":\"unknown label\"}"); return; }
    const bool changed = v != deviceAwningLabel();
    deviceSetAwningLabel(v);
    server.send(200, "application/json", "{\"ok\":true}");
    if (changed) deviceRequestRestart(1800);   // das Display baut seine Texte beim Start auf
  });
  server.on("/api/config/demo", HTTP_PUT, [] {
    StaticJsonDocument<64> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("enabled")) { server.send(400, "application/json", "{\"error\":\"enabled required\"}"); return; }
    const bool ok = deviceSetDemo(doc["enabled"].as<bool>()); server.send(ok ? 200 : 502, "application/json", ok ? "{\"ok\":true}" : "{\"error\":\"sensor offline\"}");
  });
  server.on("/api/config/shelly", HTTP_PUT, [] {
    StaticJsonDocument<128> doc;
    if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "application/json", "{\"error\":\"bad json\"}"); return; }
    const String host = doc["host"] | "";
    const bool ok = deviceSetShellyHost(host.c_str()); server.send(ok ? 200 : 422, "application/json", ok ? "{\"ok\":true}" : "{\"error\":\"host too long\"}");
  });
  server.on("/api/shelly/detect", HTTP_POST, [] {
    deviceRequestShellyDetect();          // kehrt sofort zurueck
    server.send(202, "application/json", "{\"scanning\":true}");
  });
  server.on("/api/shelly/detect", HTTP_GET, [] {
    const String ip = deviceShellyDetectResult();
    StaticJsonDocument<96> doc;
    doc["scanning"] = deviceShellyDetectBusy();
    doc["found"] = ip.length() > 0;
    doc["host"] = ip;
    String out; serializeJson(doc, out); server.send(200, "application/json", out);
  });
  server.on("/api/gas/tare", HTTP_POST, [] { const bool ok = deviceGasTare(); server.send(ok ? 200 : 502, "application/json", ok ? "{\"ok\":true}" : "{\"error\":\"sensor offline\"}"); });
  server.on("/api/gas/bottle", HTTP_PUT, [] {
    StaticJsonDocument<96> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("tare_kg") || !doc.containsKey("capacity_kg")) { server.send(400, "application/json", "{\"error\":\"tare_kg+capacity_kg required\"}"); return; }
    const bool ok = deviceGasSetBottle(doc["tare_kg"].as<float>(), doc["capacity_kg"].as<float>());
    server.send(ok ? 200 : 502, "application/json", ok ? "{\"ok\":true}" : "{\"error\":\"sensor offline\"}");
  });
  // Gas-Quelle (off/hx711/mopeka), Mopeka-Einstellungen und "jetzt als leer/voll".
  server.on("/api/gas/reader", HTTP_PUT, [] {
    StaticJsonDocument<96> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("reader")) { server.send(400, "application/json", "{\"error\":\"reader required\"}"); return; }
    const String r = doc["reader"].as<String>();
    if (r != "sensorbox" && r != "display") { server.send(422, "application/json", "{\"error\":\"reader: sensorbox|display\"}"); return; }
    deviceSetGasReader(r == "display" ? 1 : 0);
    server.send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/gas/source", HTTP_PUT, [] {
    StaticJsonDocument<96> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("source")) { server.send(400, "application/json", "{\"error\":\"source required\"}"); return; }
    const String q = doc["source"].as<String>();
    const uint8_t quelle = q == "off" ? GAS_SRC_OFF : q == "hx711" ? GAS_SRC_HX711 : q == "mopeka" ? GAS_SRC_MOPEKA : q == "senso4s" ? GAS_SRC_SENSO4S : 255;
    if (quelle == 255) { server.send(422, "application/json", "{\"error\":\"source: off|hx711|mopeka|senso4s\"}"); return; }
    const bool ok = deviceSetGasSource(quelle);
    server.send(ok ? 200 : 502, "application/json", ok ? "{\"ok\":true}" : "{\"error\":\"sensor offline, wird beim Verbinden nachgeholt\"}");
  });
  server.on("/api/gas/mopeka", HTTP_PUT, [] {
    StaticJsonDocument<160> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("fill_kg")) { server.send(400, "application/json", "{\"error\":\"fill_kg required\"}"); return; }
    const bool ok = deviceMopekaSave(doc["fill_kg"].as<float>(), doc["empty_mm"] | 0.0F, doc["full_mm"] | 0.0F);
    server.send(ok ? 200 : 422, "application/json", ok ? "{\"ok\":true}" : "{\"error\":\"ungueltige Werte oder Sensor offline\"}");
  });
  server.on("/api/gas/senso4s", HTTP_PUT, [] {
    StaticJsonDocument<160> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("action")) { server.send(400, "application/json", "{\"error\":\"action required\"}"); return; }
    const String a = doc["action"].as<String>();
    const uint8_t aktion = a == "read" ? 0 : a == "write" ? 1 : a == "zero" ? 2 : 255;
    if (aktion == 255) { server.send(422, "application/json", "{\"error\":\"action: read|write|zero\"}"); return; }
    const bool ok = deviceSenso4sAction(aktion, doc["empty_kg"] | NAN, doc["capacity_kg"] | NAN, doc["usage"] | 0);
    server.send(ok ? 200 : 422, "application/json", ok ? "{\"ok\":true}" : "{\"error\":\"ungueltige Werte oder Sensor offline\"}");
  });
  server.on("/api/gas/mark", HTTP_POST, [] {
    StaticJsonDocument<64> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("point")) { server.send(400, "application/json", "{\"error\":\"point required\"}"); return; }
    const String p = doc["point"].as<String>();
    if (p != "empty" && p != "full") { server.send(422, "application/json", "{\"error\":\"point: empty|full\"}"); return; }
    const bool ok = deviceMopekaMark(p == "full");
    server.send(ok ? 200 : 502, "application/json", ok ? "{\"ok\":true}" : "{\"error\":\"sensor offline\"}");
  });
  server.on("/api/telemetry", HTTP_GET, [] { server.send(200, "application/json", combinedTelemetryJson()); });
  server.on("/api/config/calibration", HTTP_GET, [] { server.send(200, "application/json", calibrationJson(snapshotTelemetry())); });
  server.on("/api/config/calibration", HTTP_PUT, [] {
    StaticJsonDocument<512> doc;
    if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "application/json", "{\"error\":\"bad json\"}"); return; }
    Telemetry desired = snapshotTelemetry();
    desired.tankEmptyMm = doc["tank"]["emptyMm"] | desired.tankEmptyMm;
    desired.tankFullMm = doc["tank"]["fullMm"] | desired.tankFullMm;
    desired.tankCapacityL = doc["tank"]["capacityL"] | desired.tankCapacityL;
    desired.vehicleLengthMm = doc["level"]["lengthMm"] | desired.vehicleLengthMm;
    desired.vehicleWidthMm = doc["level"]["widthMm"] | desired.vehicleWidthMm;
    const bool ok = putCalibration(desired);
    server.send(ok ? 200 : 502, "application/json", ok ? calibrationJson(snapshotTelemetry()) : "{\"error\":\"sensor unavailable\"}");
  });
  server.on("/api/level/zero", HTTP_POST, [] { const bool ok=deviceZeroLevel(); server.send(ok?200:502,"application/json",ok?"{\"ok\":true}":"{\"error\":\"sensor unavailable\"}"); });
  server.on("/api/victron", HTTP_GET, [] { StaticJsonDocument<128> doc; doc["key_configured"]=false; doc["online"]=sensorLink.connected(); doc["source"]="BLE-Link"; String out;serializeJson(doc,out);server.send(200,"application/json",out); });
  server.on("/api/victron", HTTP_PUT, [] { StaticJsonDocument<128> doc; if(deserializeJson(doc,server.arg("plain"))||!doc.containsKey("key")){server.send(400,"application/json","{\"error\":\"key required\"}");return;} const String key=doc["key"].as<String>(); const bool ok=deviceSetVictron(key.c_str()); server.send(ok?200:502,"application/json",ok?"{\"ok\":true}":"{\"error\":\"invalid key or sensor offline\"}"); });
  server.on("/api/system", HTTP_GET, [] { const Telemetry t=snapshotTelemetry(); StaticJsonDocument<1024> doc; doc["heap_free"]=ESP.getFreeHeap();doc["heap_min"]=esp_get_minimum_free_heap_size();doc["heap_largest"]=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);doc["psram_free"]=ESP.getFreePsram();doc["uptime_ms"]=millis();doc["sd_online"]=sdOnline;doc["sta_connected"]=WiFi.status()==WL_CONNECTED;doc["ap_clients"]=WiFi.softAPgetStationNum();doc["firmware"]=FIRMWARE_VERSION;doc["sensor_firmware"]=t.sensorFirmware;doc["sensor_online"]=t.sensorOnline;doc["ble_disconnects"]=sensorLink.disconnects();doc["ble_encrypted"]=sensorLink.encrypted();doc["energy_price"]=t.energyPricePerKwh;doc["shore_cost_today"]=t.shoreCostToday;doc["logging"]=loggingEnabled;
    lv_mem_monitor_t mon; const bool lvOk = lvglMemMonitor(mon);
    doc["lv_ready"]=lvOk; doc["lv_total"]=mon.total_size; doc["lv_free"]=mon.free_size; doc["lv_used"]=mon.total_size-mon.free_size; doc["lv_max_used"]=mon.max_used; doc["lv_frag"]=mon.frag_pct;
    doc["cpu_mhz"]=getCpuFrequencyMhz();
    // Stack-Reserve (Bytes) der wichtigsten Tasks; uxTaskGetStackHighWaterMark
    // liefert auf ESP32 die minimale je freie Stackgroesse -> je hoeher, desto sicherer.
    doc["task_loop_hwm"]=(uint32_t)uxTaskGetStackHighWaterMark(nullptr);
    doc["task_sensor_hwm"]=sensorTaskHandle?(uint32_t)uxTaskGetStackHighWaterMark(sensorTaskHandle):0;
    // Framebuffer-Messwerte (Phase 11) ueber HTTP statt Serial: die
    // USB-Serial/JTAG-Einheit meldet sich nach dem Flashen nicht zuverlaessig
    // wieder an, HTTP ist der belastbarere Weg an diese Zahlen.
    { uint32_t fbF=0, fbFl=0, fbMax=0, fbAvg=0, fbSpaet=0;
      if (displayOnline) boardDisplayFbDiag(fbF, fbFl, fbMax, fbAvg, fbSpaet);
      JsonObject fb = doc.createNestedObject("fb");
      fb["frames"] = fbF; fb["flushes"] = fbFl;
      fb["switch_max_us"] = fbMax; fb["switch_avg_us"] = fbAvg;
      fb["late_writes"] = fbSpaet; }
    String out;serializeJson(doc,out);server.send(200,"application/json",out); });
  server.on("/api/status", HTTP_GET, [] {
    const Telemetry t = anzeigeTelemetry();
    const SystemStatusReport r = computeSystemStatus(t, deviceModulesMask(), millis());
    StaticJsonDocument<1280> doc;
    doc["api_level"] = 3;
    doc["overall"] = severityName(r.overall);
    doc["link"] = linkStateName(r.link);
    doc["sensor_age_ms"] = (r.sensorAgeMs == UINT32_MAX) ? -1 : (long)r.sensorAgeMs;
    doc["simulation"] = r.simulation;
    doc["safe_mode"] = safeMode;
    JsonArray arr = doc.createNestedArray("modules");
    for (uint8_t i = 0; i < r.count; ++i) {
      JsonObject o = arr.createNestedObject();
      o["name"] = moduleName(r.modules[i].id);
      o["state"] = modStateName(r.modules[i].state);
      o["severity"] = severityName(r.modules[i].severity);
      o["message"] = r.modules[i].message;
      o["enabled"] = moduleEnabled(deviceModulesMask(), r.modules[i].id);
    }
    String out; serializeJson(doc, out); server.send(200, "application/json", out); });
  // Ladesteuerung (Plug am Ladegeraet), geschuetzt wie die uebrige Konfiguration.
  server.on("/api/charge", HTTP_GET, [] { server.send(200, "application/json", ladest::json()); });
  server.on("/api/charge", HTTP_PUT, [] {
    StaticJsonDocument<256> doc;
    if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "application/json", "{\"error\":\"bad json\"}"); return; }
    if (doc.containsKey("min") || doc.containsKey("max")) { const ladest::Status z = ladest::status(); ladest::setzeEigenes(doc["min"] | z.eigenMin, doc["max"] | z.eigenMax); }
    if (doc.containsKey("full_auto")) ladest::setzeVollAuto(doc["full_auto"]);
    if (doc.containsKey("full_now")) ladest::setzeVollJetzt(doc["full_now"]);
    if (doc.containsKey("departure") || doc.containsKey("departure_target")) {
      const ladest::Status z = ladest::status();
      const uint32_t ab = doc["departure"] | z.abfahrt;
      const time_t uhr = time(nullptr);
      if (ab && doc.containsKey("departure")) {
        if (uhr < 1700000000) { server.send(409, "application/json", "{\"error\":\"clock not set\"}"); return; }
        if (ab <= static_cast<uint32_t>(uhr) || ab > static_cast<uint32_t>(uhr) + 366UL * 86400UL) { server.send(422, "application/json", "{\"error\":\"departure out of range\"}"); return; }
      }
      ladest::setzeAbfahrt(ab, doc["departure_target"] | z.abfahrtZiel);
    }
    if (doc.containsKey("profile") && !ladest::setzeProfil(doc["profile"] | -1)) { server.send(422, "application/json", "{\"error\":\"run the switch test first\"}"); return; }
    server.send(200, "application/json", ladest::json());
  });
  server.on("/api/charge/action", HTTP_POST, [] {
    StaticJsonDocument<128> doc;
    if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "application/json", "{\"error\":\"bad json\"}"); return; }
    const String was = doc["action"] | "";
    bool ok = true;
    if (was == "search") ladest::sucheAnfordern();
    else if (was == "assign") ok = ladest::zuweisen(doc["host"] | "", doc["from_shore"] | false);
    else if (was == "test") ok = ladest::testStarten();
    else if (was == "confirm") ok = ladest::bestaetigen();
    else if (was == "remove") ladest::entfernen();
    else if (was == "shore") ok = ladest::setzeLandstrom(doc["host"] | "");
    else ok = false;
    server.send(ok ? 200 : 422, "application/json", ok ? ladest::json() : String("{\"error\":\"not possible\"}"));
  });
  server.on("/api/climate", HTTP_GET, [] { server.send(200, "application/json", klimaJson()); });
  server.on("/api/climate", HTTP_PUT, [] {
    StaticJsonDocument<256> doc;
    if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "application/json", "{\"error\":\"bad json\"}"); return; }
    klima::Einstellung e = klimast::einstellung();
    auto zahl = [&doc](const char* k, uint8_t& ziel, int min, int max) {
      if (!doc.containsKey(k)) return true;
      const int v = doc[k] | -1;
      if (v < min || v > max) return false;
      ziel = static_cast<uint8_t>(v);
      return true;
    };
    if (!zahl("target", e.wunsch, klima::kWunschMin, klima::kWunschMax) || !zahl("night_from", e.nachtVon, 0, 23) ||
        !zahl("night_to", e.nachtBis, 0, 23) || !zahl("night_level", e.nachtStufe, 1, 4) || !zahl("day_level", e.tagStufe, 1, 4)) {
      server.send(422, "application/json", "{\"error\":\"value out of range\"}"); return;
    }
    if (doc.containsKey("heating")) e.heizen = doc["heating"];
    const bool aendern = doc.containsKey("target") || doc.containsKey("night_from") || doc.containsKey("night_to") ||
                         doc.containsKey("night_level") || doc.containsKey("day_level") || doc.containsKey("heating");
    if (doc.containsKey("on") && doc["on"].as<bool>() && !ir::genutzt()) { server.send(409, "application/json", "{\"error\":\"climate control not in use\"}"); return; }
    if (aendern) klimast::setze(e);
    if (doc.containsKey("on")) klimast::schalte(doc["on"]);
    server.send(200, "application/json", klimaJson());
  });
  server.on("/api/warnings", HTTP_GET, [] { server.send(200, "application/json", warnz::json(anzeigeTelemetry())); });
  server.on("/api/warnings/ack", HTTP_POST, [] {
    StaticJsonDocument<128> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc["id"].is<const char*>()) { server.send(400, "application/json", "{\"error\":\"id required\"}"); return; }
    if (!warnz::quittiere(warn::idAus(doc["id"].as<const char*>()))) { server.send(404, "application/json", "{\"error\":\"warning not active\"}"); return; }
    server.send(200, "application/json", warnz::json(anzeigeTelemetry()));
  });
  server.on("/api/config/warnings", HTTP_GET, [] { server.send(200, "application/json", warnSettingsJson()); });
  server.on("/api/config/warnings", HTTP_PUT, [] {
    StaticJsonDocument<256> doc;
    if (deserializeJson(doc, server.arg("plain"))) { server.send(400, "application/json", "{\"error\":\"bad json\"}"); return; }
    warnz::Einstellungen e = warnz::einstellungen();   // nicht genannte Werte bleiben
    e.tankAussen = doc["tank_outside"] | e.tankAussen;
    e.frostHinweisC = doc["frost_hint_c"] | e.frostHinweisC;
    e.frostWarnungC = doc["frost_warn_c"] | e.frostWarnungC;
    e.frostAlarmC = doc["frost_alarm_c"] | e.frostAlarmC;
    e.absicherungA = doc["shore_fuse_a"] | e.absicherungA;
    e.autark = doc["off_grid"] | e.autark;
    if (!warnz::setzeEinstellungen(e)) { server.send(422, "application/json", "{\"error\":\"value out of range\"}"); return; }
    server.send(200, "application/json", warnSettingsJson());
  });
  // Abfahrts-Checkliste: alles geschuetzt (nicht in der Liste offener Pfade).
  server.on("/api/checklist", HTTP_GET, [] { server.send(200, "application/json", checkliste::json()); });
  server.on("/api/checklist/item", HTTP_POST, [] {
    StaticJsonDocument<192> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc["id"].is<const char*>() ||
        (!doc["checked"].is<bool>() && !doc["hidden"].is<bool>())) {
      server.send(400, "application/json", "{\"error\":\"id and checked or hidden required\"}"); return;
    }
    const char* id = doc["id"].as<const char*>();
    bool bekannt = false;
    check::Punkt p;
    for (int i = 0; i < checkliste::liste().anzahl(); ++i)
      if (checkliste::liste().punkt(i, p) && !strcmp(p.id, id)) { bekannt = true; break; }
    if (!bekannt) { server.send(404, "application/json", "{\"error\":\"unknown item\"}"); return; }
    if (doc["hidden"].is<bool>()) checkliste::blende(id, doc["hidden"].as<bool>());
    if (doc["checked"].is<bool>() && !checkliste::hake(id, doc["checked"].as<bool>())) {
      server.send(409, "application/json", "{\"error\":\"shore power still connected\"}"); return;
    }
    server.send(200, "application/json", checkliste::json());
  });
  server.on("/api/checklist/add", HTTP_POST, [] {
    StaticJsonDocument<192> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc["title"].is<const char*>()) { server.send(400, "application/json", "{\"error\":\"title required\"}"); return; }
    if (!checkliste::neu(doc["title"].as<const char*>())) { server.send(422, "application/json", "{\"error\":\"title invalid or list full\"}"); return; }
    server.send(200, "application/json", checkliste::json());
  });
  server.on("/api/checklist/remove", HTTP_POST, [] {
    StaticJsonDocument<128> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc["id"].is<const char*>()) { server.send(400, "application/json", "{\"error\":\"id required\"}"); return; }
    if (!checkliste::loesche(doc["id"].as<const char*>())) { server.send(404, "application/json", "{\"error\":\"unknown custom item\"}"); return; }
    server.send(200, "application/json", checkliste::json());
  });
  server.on("/api/checklist/reset", HTTP_POST, [] { checkliste::zuruecksetzen(); server.send(200, "application/json", checkliste::json()); });
  // CO2-Sensor: 202 = an die Sensor-Box gesendet; das Ergebnis steht danach unter co2.result.
  server.on("/api/config/co2", HTTP_PUT, [] {
    StaticJsonDocument<128> doc;
    const Telemetry t = snapshotTelemetry();
    if (deserializeJson(doc, server.arg("plain")) || (!doc["mode"].is<const char*>() && !doc["asc"].is<bool>())) {
      server.send(400, "application/json", "{\"error\":\"mode or asc required\"}"); return;
    }
    bool aus = t.co2Mode != 0, asc = t.co2Asc != 0;
    if (doc["mode"].is<const char*>()) {
      const char* mode = doc["mode"].as<const char*>();
      if (!strcmp(mode, "off")) aus = true;
      else if (!strcmp(mode, "auto")) aus = false;
      else { server.send(422, "application/json", "{\"error\":\"mode must be auto or off\"}"); return; }
    }
    if (doc["asc"].is<bool>()) asc = doc["asc"].as<bool>();
    if (!t.co2Known) { server.send(409, "application/json", "{\"error\":\"sensor box without co2 support or not connected\"}"); return; }
    if (!deviceCo2Config(aus, asc)) { server.send(503, "application/json", "{\"error\":\"sensor offline\"}"); return; }
    server.send(202, "application/json", "{\"ok\":true}");
  });
  server.on("/api/co2/calibrate", HTTP_POST, [] {
    StaticJsonDocument<96> doc;
    int ppm = 425;
    if (server.arg("plain").length() && !deserializeJson(doc, server.arg("plain"))) ppm = doc["ref_ppm"] | 425;
    if (ppm < 400 || ppm > 2000) { server.send(422, "application/json", "{\"error\":\"ref_ppm 400-2000\"}"); return; }
    if (!snapshotTelemetry().co2Known) { server.send(409, "application/json", "{\"error\":\"sensor box without co2 support or not connected\"}"); return; }
    if (!deviceCo2Calibrate(static_cast<uint16_t>(ppm))) { server.send(503, "application/json", "{\"error\":\"sensor offline\"}"); return; }
    server.send(202, "application/json", "{\"ok\":true}");
  });
  server.on("/api/config/energy", HTTP_GET, [] { const Telemetry t=snapshotTelemetry(); StaticJsonDocument<96> doc; doc["price"]=t.energyPricePerKwh; String out;serializeJson(doc,out);server.send(200,"application/json",out); });
  server.on("/api/config/energy", HTTP_PUT, [] { StaticJsonDocument<96> doc; if(deserializeJson(doc,server.arg("plain"))||!doc["price"].is<float>()){server.send(422,"application/json","{\"error\":\"price must be a number\"}");return;} float price=doc["price"].as<float>(); if(price<0||price>10){server.send(422,"application/json","{\"error\":\"price out of range\"}");return;} displayPrefs.putFloat("energyPrice",price); Telemetry next=snapshotTelemetry(); next.energyPricePerKwh=price; next.shoreCostToday=next.shoreKwhToday*price; publishTelemetry(next); StaticJsonDocument<96> res; res["price"]=price; String out;serializeJson(res,out);server.send(200,"application/json",out); });
  server.on("/api/trip/start", HTTP_POST, [] { deviceResetTrip(); server.send(200,"application/json","{\"ok\":true}"); });
  server.on("/api/trip/stop", HTTP_POST, [] { deviceStopTrip(); server.send(200,"application/json","{\"ok\":true}"); });
  server.on("/api/network", HTTP_GET, [] { const bool sta=WiFi.status()==WL_CONNECTED; StaticJsonDocument<512> doc;doc["ap_ssid"]=CARAVAN_AP_SSID;doc["ap_ip"]=WiFi.softAPIP().toString();doc["ap_clients"]=WiFi.softAPgetStationNum();doc["sta_connected"]=sta;doc["sta_ip"]=WiFi.localIP().toString();doc["sta_ssid"]=sta?WiFi.SSID():"";doc["sta_rssi"]=sta?WiFi.RSSI():0;String out;serializeJson(doc,out);server.send(200,"application/json",out); });
  server.on("/api/wifi/scan", HTTP_GET, [] {
    const int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_FAILED) {
      if (!deviceStartWifiScan()) {
        server.send(503, "application/json", "{\"error\":\"WLAN-Suche konnte nicht starten\"}");
        return;
      }
      server.send(200, "application/json", "{\"scanning\":true,\"networks\":[]}"); return;
    }
    if (n == WIFI_SCAN_RUNNING) { server.send(200, "application/json", "{\"scanning\":true,\"networks\":[]}"); return; }
    StaticJsonDocument<1536> doc; doc["scanning"] = false;
    JsonArray arr = doc.createNestedArray("networks");
    for (int i = 0; i < n && i < 14; ++i) {
      JsonObject o = arr.createNestedObject();
      // SSIDs sind Fremdtext aus der Luft -> gleiche Bereinigung wie BLE-Namen.
      o["ssid"] = sanitizeDeviceName(WiFi.SSID(i).c_str()); o["rssi"] = WiFi.RSSI(i);
      o["open"] = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    }
    WiFi.scanDelete();
    String out; serializeJson(doc, out); server.send(200, "application/json", out);
  });
  server.on("/api/wifi/connect", HTTP_PUT, [] {
    StaticJsonDocument<256> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("ssid")) { server.send(400, "application/json", "{\"error\":\"ssid required\"}"); return; }
    const String ssid = doc["ssid"].as<String>();
    const String pass = doc["password"] | "";
    const bool ok = deviceWifiConnect(ssid.c_str(), pass.c_str());
    server.send(ok ? 200 : 422, "application/json", ok ? "{\"ok\":true}" : "{\"error\":\"invalid ssid\"}");
  });
  server.on("/api/wifi/disconnect", HTTP_PUT, [] {
    deviceWifiDisconnect();
    server.send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/sensor/status", HTTP_GET, [] { const Telemetry t=snapshotTelemetry(); StaticJsonDocument<256> doc; doc["connected"]=sensorLink.connected(); doc["online"]=t.sensorOnline; doc["firmware"]=t.sensorFirmware; doc["simulation"]=t.simulation; String out;serializeJson(doc,out);server.send(200,"application/json",out); });
  server.on("/api/ble/scan", HTTP_POST, [] { deviceBleScan(); server.send(200, "application/json", "{\"scanning\":true}"); });
  server.on("/api/ble/scan", HTTP_GET, [] {
    StaticJsonDocument<1024> doc;
    doc["scanning"] = deviceBleScanBusy();
    doc["selected"] = deviceSelectedSensor();
    doc["connected"] = sensorLink.connected();
    JsonArray arr = doc.createNestedArray("devices");
    DeviceBleFound found[8];
    const size_t n = deviceBleResults(found, 8);
    for (size_t i = 0; i < n; ++i) {
      JsonObject o = arr.createNestedObject();
      o["mac"] = found[i].mac; o["name"] = sanitizeDeviceName(found[i].name.c_str());
      o["rssi"] = found[i].rssi; o["active"] = found[i].active;
    }
    String out; serializeJson(doc, out); server.send(200, "application/json", out);
  });
  server.on("/api/ble/select", HTTP_PUT, [] {
    StaticJsonDocument<128> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("mac")) { server.send(400, "application/json", "{\"error\":\"mac required\"}"); return; }
    const String mac = doc["mac"].as<String>();
    const bool ok = deviceSelectSensor(mac.c_str());
    server.send(ok ? 200 : 422, "application/json", ok ? "{\"ok\":true}" : "{\"error\":\"invalid mac\"}");
  });
  server.on("/api/device/scan", HTTP_POST, [] {
    StaticJsonDocument<64> doc; if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("role")) { server.send(400, "application/json", "{\"error\":\"role required\"}"); return; }
    deviceScanPeripheral(doc["role"].as<uint8_t>()); server.send(200, "application/json", "{\"scanning\":true}");
  });
  server.on("/api/device/scan", HTTP_GET, [] {
    // Kandidaten beider Rollen + aktuelle Auswahl.
    // Das JSON wurde hier frueher von Hand zusammengesetzt. Die Namen stammen
    // aus fremden BLE-Advertisements: ein Name mit " oder \ zerlegte damit die
    // Antwort, Steuerzeichen machten sie unparsebar. Serialisierung deshalb
    // ueber ArduinoJson, das Anfuehrungszeichen, Backslashes, Steuerzeichen und
    // Unicode korrekt maskiert.
    bool scanning = false; char selBms[18] = "", selVic[18] = "", selMop[18] = "", selSen[18] = "";
    DevicePeripheral bms[6], vic[6], mop[6], sen[6];
    const size_t nb = devicePeripheralResults(BLE_DEV_BMS, bms, 6, &scanning, selBms);
    const size_t nv = devicePeripheralResults(BLE_DEV_VICTRON, vic, 6, &scanning, selVic);
    const size_t nm = devicePeripheralResults(BLE_DEV_MOPEKA, mop, 6, &scanning, selMop);
    const size_t ns = devicePeripheralResults(BLE_DEV_SENSO4S, sen, 6, &scanning, selSen);
    StaticJsonDocument<2560> doc;
    doc["scanning"] = scanning;
    doc["selected_bms"] = selBms;
    doc["selected_victron"] = selVic;
    doc["selected_mopeka"] = selMop;
    doc["selected_senso4s"] = selSen;
    JsonArray arr = doc.createNestedArray("devices");
    auto emit = [&](const DevicePeripheral* a, size_t n, int role) {
      for (size_t i = 0; i < n; ++i) {
        JsonObject o = arr.createNestedObject();
        o["mac"] = a[i].mac;
        o["name"] = sanitizeDeviceName(a[i].name);
        o["rssi"] = a[i].rssi;
        o["role"] = role;
      }
    };
    emit(bms, nb, 0); emit(vic, nv, 1); emit(mop, nm, 3); emit(sen, ns, 4);
    String out; serializeJson(doc, out); server.send(200, "application/json", out);
  });
  server.on("/api/device/select", HTTP_PUT, [] {
    StaticJsonDocument<128> doc; if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("role") || !doc.containsKey("mac")) { server.send(400, "application/json", "{\"error\":\"role+mac required\"}"); return; }
    const String mac = doc["mac"].as<String>(); const bool ok = deviceSelectPeripheral(doc["role"].as<uint8_t>(), mac.c_str());
    server.send(ok ? 200 : 422, "application/json", ok ? "{\"ok\":true}" : "{\"error\":\"invalid mac\"}");
  });
  server.on("/api/device/clear", HTTP_PUT, [] {
    StaticJsonDocument<64> doc; if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("role")) { server.send(400, "application/json", "{\"error\":\"role required\"}"); return; }
    deviceClearPeripheral(doc["role"].as<uint8_t>()); server.send(200, "application/json", "{\"ok\":true}");
  });
  server.on("/api/config/ap", HTTP_GET, [] { StaticJsonDocument<128> doc; doc["ssid"]=deviceApSsid(); String out;serializeJson(doc,out);server.send(200,"application/json",out); });
  server.on("/api/config/ap", HTTP_PUT, [] {
    StaticJsonDocument<160> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("ssid")) { server.send(400, "application/json", "{\"error\":\"ssid required\"}"); return; }
    const String ssid = doc["ssid"].as<String>();
    const String pass = doc["password"] | "";
    const bool passProvided = doc.containsKey("password");
    const bool openNetwork = doc["open_network"] | false;   // muss ausdruecklich kommen
    const int rc = deviceSetApConfig(ssid.c_str(), pass.c_str(), passProvided, openNetwork);
    // Antwort geht noch ueber den alten AP raus; das Handy muss sich danach neu verbinden.
    if (rc == 0) { server.send(200, "application/json", "{\"ok\":true,\"reconnect\":true}"); return; }
    const char* msg = rc == 1 ? "{\"error\":\"ssid muss 1-32 zeichen haben\"}"
                    : rc == 2 ? "{\"error\":\"passwort muss 8-63 zeichen haben\"}"
                              : "{\"error\":\"offener ap nur mit open_network=true\"}";
    server.send(422, "application/json", msg);
  });
  server.on("/api/history", HTTP_GET, [] {
    HistoryData h;
    const uint8_t days = server.arg("days") == "7" ? 7 : 1;
    if (!deviceLoadHistoryPeriod(h, days) || !h.available) {
      // Noch nichts berechnet: im Hintergrund laeuft es, die Seite fragt gleich noch einmal.
      server.send(200, "application/json", deviceHistoryLoading() ? "{\"available\":false,\"loading\":true}"
                                                                    : "{\"available\":false}");
      return;
    }
    String out; out.reserve(4600);
    out += "{\"available\":true,\"samples\":"; out += h.samples;
    out += ",\"days\":"; out += (unsigned)days;
    // Nicht endliche Werte MUESSEN als JSON-null raus. Vorher erzeugte
    // snprintf("%.1f", NAN) das literale "nan" - das ist kein gueltiges JSON,
    // JSON.parse() bricht ab und die ganze Verlaufsseite blieb leer, sobald
    // ein Fuehler fehlte.
    auto num = [&](float v, int nk) {
      if (!isfinite(v)) { out += "null"; return; }
      char b[16]; snprintf(b, sizeof(b), nk == 0 ? "%.0f" : (nk == 1 ? "%.1f" : "%.2f"), (double)v);
      out += b;
    };
    auto arr = [&](const char* key, const float* series) {
      out += ",\""; out += key; out += "\":[";
      for (int i = 0; i < h.count; ++i) { if (i) out += ','; num(series[i], 1); }
      out += "]";
    };
    arr("inside", h.inside); arr("awning", h.awning); arr("outside", h.outside);
    arr("battery", h.battery); arr("solar", h.solar); arr("shore", h.shore); arr("water", h.water); arr("pressure", h.pressure); arr("co2", h.co2);
    // Die Min/Max-Startwerte (+-1e9) duerfen nie als Messwert erscheinen:
    // ohne einen einzigen gueltigen Wert kam vorher 1000000000.0 in der Antwort.
    auto agg = [&](const char* key, float v, int nk) { out += ",\""; out += key; out += "\":"; num(v, nk); };
    agg("inside_min", h.insideMin, 1); agg("inside_max", h.insideMax, 1);
    agg("awning_min", h.awningMin, 1); agg("awning_max", h.awningMax, 1);
    agg("outside_min", h.outsideMin, 1); agg("outside_max", h.outsideMax, 1);
    agg("battery_min", h.batteryMin, 1); agg("battery_max", h.batteryMax, 1);
    agg("solar_kwh", h.solarKwh, 2); agg("shore_kwh", h.shoreKwh, 2);
    agg("water_delta", h.waterDelta, 0);
    agg("pressure_min", h.pressureMin, 1); agg("pressure_max", h.pressureMax, 1);
    out += ",\"pressure_sealevel\":"; out += h.pressureSeaLevel ? "true" : "false";
    agg("co2_min", h.co2Min, 0); agg("co2_max", h.co2Max, 0);
    // Zeitfenster ausweisen: die Kennzahlen decken den ganzen gelesenen
    // Ausschnitt ab, das Diagramm nur dessen Ende. Ohne diese Angabe war der
    // Unterschied nicht erkennbar.
    out += ",\"window_start\":"; out += (long)h.windowStartEpoch;
    out += ",\"window_end\":";   out += (long)h.windowEndEpoch;
    out += ",\"chart_start\":";  out += (long)h.chartStartEpoch;
    out += ",\"gaps\":";         out += (unsigned long)h.gaps;
    out += ",\"restarts\":";     out += (unsigned long)h.restarts;
    out += "}";
    server.send(200, "application/json", out);
  });
  server.on("/api/history.csv", HTTP_GET, [] {
    if (!sdOnline) { server.send(503, "text/plain", "SD offline"); return; }
    // Die Sperre muss ueber den ganzen Versand gehalten werden, sonst schriebe
    // der Sensortask mitten in die Datei, die hier gerade gelesen wird.
    // Grosszuegiger warten als die Schreiber: ein Download ist selten.
    SdLock sperre(2000);
    if (!sperre) { server.send(503, "text/plain", "SD gerade belegt"); return; }
    File f = SD.open("/logs/current.csv", FILE_READ);
    if (!f) { server.send(404, "text/plain", "keine Logdatei"); return; }
    server.sendHeader("Content-Disposition", "attachment; filename=caravan-verlauf.csv");
    server.streamFile(f, "text/csv");
    f.close();
  });
  server.on("/api/logging", HTTP_GET, [] { StaticJsonDocument<64> doc; doc["enabled"]=loggingEnabled; String out;serializeJson(doc,out);server.send(200,"application/json",out); });
  server.on("/api/logging", HTTP_PUT, [] {
    StaticJsonDocument<64> doc;
    if (deserializeJson(doc, server.arg("plain")) || !doc.containsKey("enabled")) { server.send(400, "application/json", "{\"error\":\"enabled required\"}"); return; }
    loggingEnabled = doc["enabled"].as<bool>();
    displayPrefs.putBool("logging", loggingEnabled);   // ueberlebt jetzt den Neustart
    StaticJsonDocument<64> res; res["enabled"]=loggingEnabled; String out;serializeJson(res,out);server.send(200,"application/json",out);
  });
  server.on("/api/backup", HTTP_GET, [] {
    // Alle persistierten Einstellungen als JSON zum Sichern (Download aufs Handy).
    const Telemetry t=snapshotTelemetry();
    StaticJsonDocument<768> doc;
    doc["firmware"]=FIRMWARE_VERSION; doc["ap_ssid"]=deviceApSsid();
    doc["energy_price"]=t.energyPricePerKwh; doc["sensor_mac"]=deviceSelectedSensor();
    doc["brightness"]=deviceLoadBrightness(); doc["night"]=deviceLoadNight();
    doc["auto_dim"]=deviceLoadAutoDimOn(); doc["dim_start"]=deviceLoadAutoDimStart(); doc["dim_end"]=deviceLoadAutoDimEnd(); doc["dim_night_pct"]=deviceLoadAutoDimNightPct();
    doc["dim_sun"]=deviceLoadDimSun(); doc["dim_ort"]=deviceLoadDimOrt(); doc["dim_offset_min"]=deviceLoadDimOffset();
    doc["tank_empty_mm"]=t.tankEmptyMm; doc["tank_full_mm"]=t.tankFullMm; doc["tank_capacity_l"]=t.tankCapacityL;
    doc["vehicle_length_mm"]=t.vehicleLengthMm; doc["vehicle_width_mm"]=t.vehicleWidthMm;
    server.sendHeader("Content-Disposition", "attachment; filename=caravan-einstellungen.json");
    String out;serializeJson(doc,out);server.send(200,"application/json",out);
  });
  // Kein Captive Portal: unbekannte Pfade werden nicht umgeleitet.
  server.onNotFound([]() { server.send(404, "text/plain", "404"); });
  server.begin();
}

// 0 bedeutet: beim naechsten Durchgang sofort messen.
uint32_t g_sdPlatzcheckAt = 0;                          // 0 = beim naechsten Mal sofort

uint32_t g_sdRetryAt = 0;  // Wiederanlauf auch nach fehlgeschlagenem Erst-Mount
uint8_t g_sdFails = 0;
// Lief die Karte seit dem Start noch nie, sucht das Geraet nur kurz (Start und die erste
// Minute, weil manche Karten nach einem Warmstart langsam antworten) und gibt dann auf.
// Jeder Versuch haelt die Oberflaeche 1-2 s an. Wieder gesucht wird erst auf Knopfdruck
// (Einstellungen -> System -> SD-Karte neu suchen) oder nach einem Neustart.
bool g_sdEverOnline = false;
volatile bool g_sdGaveUp = false;
constexpr uint8_t kSdMaxFailsNeverOnline = 5;   // Versuche nach 5, 10, 20, 40 s, dann Schluss

void beginStorage() {
  // microSD ueber FSPI. Der Karten-CS liegt an der IO-Erweiterung (EXIO4), nicht an einem
  // GPIO. Da der SPI-Bus ausschliesslich die Karte traegt, halten wir CS ueber
  // den Expander aktiv und geben der SD-Bibliothek einen unbenutzten Dummy-CS.
  // Vor CMD0 bekommt die Karte mit CS HIGH Aufwecktakte, damit sie zuverlaessig
  // in den SPI-Modus wechselt.
  sdOnline = false;
  // ZWINGEND vor jedem erneuten Versuch: SDFS::begin() gibt sofort true
  // zurueck, solange noch ein Kartentreiber registriert ist ("if (_pdrv !=
  // 0xFF) return true;") - es findet dann gar kein neuer Anlauf statt. Wird
  // die Karte im Betrieb gezogen, bleibt dieser Treiber stehen, und der
  // Wiederanlauf haette "Karte bereit" gemeldet, waehrend die Karte draussen
  // liegt. SD.end() prueft selbst und ist beim allerersten Start folgenlos.
  SD.end();
  pinMode(config::SD_CS_DUMMY, OUTPUT);
  digitalWrite(config::SD_CS_DUMMY, HIGH);
  sdSpi.begin(config::SD_SCK, config::SD_MISO, config::SD_MOSI, config::SD_CS_DUMMY);
  board.setSdSelected(false);  // CS HIGH
  sdSpi.beginTransaction(SPISettings(400000, MSBFIRST, SPI_MODE0));
  for (uint8_t i = 0; i < 12; ++i) sdSpi.transfer(0xFF);
  sdSpi.endTransaction();
  board.setSdSelected(true);  // CS LOW: dedizierter Bus, Karte bleibt selektiert
  bool mounted = SD.begin(config::SD_CS_DUMMY, sdSpi, config::SD_SPI_HZ, "/sd", 5, false);
  if (!mounted) {
    // Manche Karten antworten bei 20 MHz nach einem Warmstart zu spaet.
    // Vor dem langsameren Versuch Treiber und Chip-Select sauber zuruecksetzen.
    SD.end();
    board.setSdSelected(false);
    delay(5);
    sdSpi.beginTransaction(SPISettings(400000, MSBFIRST, SPI_MODE0));
    for (uint8_t i = 0; i < 12; ++i) sdSpi.transfer(0xFF);
    sdSpi.endTransaction();
    board.setSdSelected(true);
    mounted = SD.begin(config::SD_CS_DUMMY, sdSpi, 8000000, "/sd", 5, false);
    if (mounted) sysLog(LogLevel::Warn, "SD", "Karte mit 8 MHz eingebunden");
  }
  if (mounted) {
    sdOnline = true;
    g_sdEverOnline = true;
    g_sdGaveUp = false;
    g_sdFails = 0;
    g_sdRetryAt = 0;
    g_sdPlatzcheckAt = 0;   // Platz sofort neu messen, nicht erst in 5 Minuten
    if (!SD.exists("/logs")) SD.mkdir("/logs");
    sysLog(LogLevel::Info, "SD", "Karte bereit: %llu MB",
           (unsigned long long)(SD.cardSize() / (1024ULL * 1024ULL)));
  } else {
    board.setSdSelected(false);
    // Auch der erste Fehlversuch braucht einen geplanten Wiederanlauf. Bisher
    // wurde nur nach Schreibfehlern erneut versucht; ohne Mount gab es nie
    // einen Schreibversuch und die Karte blieb bis zum Neustart offline.
    // Den Fehlerzaehler hier NICHT zuruecksetzen: sonst springt er nach jedem
    // gescheiterten Versuch wieder auf 1, noteSdFailure() zaehlt auf 2, und das
    // Geraet sucht ohne Karte dauerhaft alle ~12 s (je 1-2 s Stillstand der
    // Oberflaeche). Gemessen am 2026-12-28.
    if (!g_sdRetryAt) { if (g_sdFails == 0) g_sdFails = 1; g_sdRetryAt = millis() + 5000; }
    sysLog(LogLevel::Warn, "SD", "Keine Karte erkannt; neuer Versuch in 5 s");
  }
}

// --- Messwertprotokoll auf SD ---------------------------------------------
// Frueher: unbegrenzt wachsende current.csv (~260 KB/Tag), Schreibergebnisse
// ungeprueft, und nach dem ersten Fehler blieb sdOnline bis zum Neustart false.
constexpr size_t kCsvRotateBytes = 2u * 1024u * 1024u;  // 2 MB je Datei
constexpr int    kCsvKeepDays    = 30;                  // Archiv-Aufbewahrung
constexpr uint64_t kSdMinFreeMb  = 32;                  // darunter nicht mehr schreiben

// Aktive Datei wegrotieren; der Verlauf liest weiter current.csv.
void rotateCsvIfNeeded(size_t aktuelleGroesse) {
  if (aktuelleGroesse < kCsvRotateBytes) return;
  char ziel[40];
  const time_t jetzt = time(nullptr);
  if (jetzt > 1700000000) {
    struct tm tmv; localtime_r(&jetzt, &tmv);
    snprintf(ziel, sizeof(ziel), "/logs/%04d-%02d-%02d-%02d%02d.csv",
             tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday, tmv.tm_hour, tmv.tm_min);
  } else {
    snprintf(ziel, sizeof(ziel), "/logs/uptime-%lu.csv", (unsigned long)(millis() / 1000));
  }
  if (SD.rename("/logs/current.csv", ziel))
    sysLog(LogLevel::Info, "SD", "Messwertdatei rotiert nach %s", ziel);
}

// Archivdateien nach Alter aufraeumen (nur mit gueltiger Uhr sinnvoll).
void pruneCsvArchive() {
  const time_t jetzt = time(nullptr);
  if (jetzt <= 1700000000) return;
  File dir = SD.open("/logs");
  if (!dir) return;
  struct tm heute; localtime_r(&jetzt, &heute);
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    const char* nm = f.name();
    const char* base = strrchr(nm, '/'); base = base ? base + 1 : nm;
    int y, mo, da;
    if (sscanf(base, "%4d-%2d-%2d", &y, &mo, &da) == 3) {
      struct tm ft = {}; ft.tm_year = y - 1900; ft.tm_mon = mo - 1; ft.tm_mday = da; ft.tm_hour = 12;
      const time_t fs = mktime(&ft);
      if (jetzt - fs > (time_t)kCsvKeepDays * 86400) {
        char pfad[48]; snprintf(pfad, sizeof(pfad), "/logs/%s", base);
        f.close(); SD.remove(pfad);
        sysLog(LogLevel::Info, "SD", "Alte Messwertdatei entfernt: %s", base);
        continue;
      }
    }
    f.close();
  }
  dir.close();
}

void beginStorage();   // Vorwaertsdeklaration fuer den Wiederanlauf

// Eine Karte, die sich anmeldet, aber sekundenlang fuer einen Zugriff braucht, wird abgemeldet.
// Nach dem dritten Mal bleibt sie es: das Neuanmelden gelingt ja und wuerde endlos wiederholt.
constexpr uint32_t kSdZuLangsamUs = 3000000;
constexpr uint8_t kSdMaxLangsam = 3;
uint8_t g_sdLangsam = 0;

// SD-Fehler zaehlen und mit wachsendem Abstand erneut versuchen.
// Laeuft im Sensortask - hier darf weder LVGL noch der I2C-Bus angefasst
// werden. Die Anzeige fuehrt loop() anhand von sdOnline nach.
void noteSdFailure(const char* grund) {
  sdOnline = false;
  if (g_sdFails < 7) ++g_sdFails;
  const uint32_t wartMs = 5000u << (g_sdFails - 1);      // 5,10,20,40,80,160 s, dann 300 s
  g_sdRetryAt = millis() + (wartMs > 300000u ? 300000u : wartMs);
  if (!g_sdEverOnline && g_sdFails >= kSdMaxFailsNeverOnline) {
    g_sdRetryAt = 0;          // keine weitere Suche von selbst
    g_sdGaveUp = true;
    sysLog(LogLevel::Info, "SD", "Keine Karte gefunden - Suche beendet (Knopf: SD-Karte neu suchen)");
    return;
  }
  sysLog(LogLevel::Warn, "SD", "Fehler (%s) - neuer Versuch in %lu s",
         grund, (unsigned long)((g_sdRetryAt - millis()) / 1000));
}

void pruefeSdTempo(uint32_t dauerUs) {
  if (dauerUs < kSdZuLangsamUs) return;
  // Auch zaehlen, wenn der Zugriff nach dem langen Warten gescheitert ist und die Karte damit
  // schon als gestoert gilt: genau so verhielt sich die defekte Karte am Geraet.
  static uint32_t zuletzt = 0;
  if (millis() - zuletzt > 600000UL) g_sdLangsam = 0;   // einzelne Haenger verjaehren
  zuletzt = millis();
  if (sdOnline) noteSdFailure("Karte zu langsam");
  if (++g_sdLangsam >= kSdMaxLangsam) {
    sdOnline = false;
    g_sdRetryAt = 0;
    g_sdGaveUp = true;
    sysLog(LogLevel::Warn, "SD", "Karte dreimal zu langsam - bleibt abgemeldet (pruefen oder tauschen)");
  }
}

// Vom Knopf in den Einstellungen: die Suche von vorn beginnen (auch nach "aufgegeben").
// Der Versuch selbst laeuft wie immer in loop().
bool deviceRescanSd() {
  if (!displayOnline || sdOnline) return false;
  g_sdGaveUp = false;
  g_sdFails = 0;
  g_sdLangsam = 0;
  g_sdRetryAt = 0;
  g_sdReinitPending = true;
  return true;
}

void logTelemetry() {
  // Laeuft im Sensortask. Alle Kartenzugriffe dieser Funktion stehen unter der
  // SD-Sperre; kommt sie nicht binnen 200 ms dran, faellt dieser Durchgang aus.
  SdLock sperre(200);
  if (!sperre) return;
  // Nach einem SD-Fehler mit Backoff erneut versuchen statt bis zum Neustart
  // aufzugeben.
  if (!sdOnline) {
    if (g_sdRetryAt && static_cast<int32_t>(millis() - g_sdRetryAt) >= 0) {
      g_sdRetryAt = 0;
      g_sdReinitPending = true;   // Ausfuehrung in loop(), siehe dort
    }
    return;
  }
  if (!loggingEnabled || millis() - lastLogAt < 30000) return;
  lastLogAt = millis();

  // Platzreserve pruefen: eine volle Karte darf das Geraet nicht beschaeftigen.
  static uint32_t letzteArchivpflege = 0;
  static bool platzOk = true;
  // SD.totalBytes()/usedBytes() scannt die FAT und braucht gemessen bis zu
  // ~237 ms. Seit das hier im Sensortask laeuft, ist das unkritisch, deshalb
  // wieder alle 5 Minuten statt nur stuendlich - die Werte speisen zugleich die
  // Anzeige "x / y GB frei", die sie sonst selbst im loop()-Task erheben muesste.
  if (millis() - g_sdPlatzcheckAt > 300000 || g_sdPlatzcheckAt == 0) {
    g_sdPlatzcheckAt = millis();
    const uint64_t gesamtMb = SD.totalBytes() / (1024ULL * 1024ULL);
    // Eine gezogene Karte meldet 0 Byte GESAMT - das ist nicht "voll", sondern
    // "weg". Ohne diese Unterscheidung schlug der Platzcheck zu, setzte
    // platzOk auf false und stieg unten per "return" aus, BEVOR ein
    // Schreibversuch stattfand. Genau dieser Schreibversuch loest aber
    // noteSdFailure() aus - der ganze Wiederanlauf mit Backoff wurde also nie
    // betreten. Am Geraet nachgewiesen: "Nur noch 0 MB frei" statt eines
    // Kartenfehlers.
    if (gesamtMb == 0) { noteSdFailure("Karte antwortet nicht"); return; }
    const uint64_t freiMb = (SD.totalBytes() - SD.usedBytes()) / (1024ULL * 1024ULL);
    g_sdTotalMb = gesamtMb;
    g_sdFreeMb = freiMb;
    if (platzOk && freiMb < kSdMinFreeMb) {
      platzOk = false;
      sysLog(LogLevel::Warn, "SD", "Nur noch %llu MB frei - Protokollierung pausiert",
             (unsigned long long)freiMb);
    } else if (!platzOk && freiMb >= kSdMinFreeMb * 2) {
      platzOk = true;
      sysLog(LogLevel::Info, "SD", "Wieder Platz - Protokollierung laeuft weiter");
    }
    // Die Archivpflege listet das ganze Verzeichnis - die bleibt stuendlich.
    if (platzOk && (letzteArchivpflege == 0 || millis() - letzteArchivpflege > 3600000)) {
      letzteArchivpflege = millis();
      pruneCsvArchive();
    }
  }
  if (!platzOk) return;

  const Telemetry t = snapshotTelemetry();
  File file = SD.open("/logs/current.csv", FILE_APPEND);
  if (!file) { noteSdFailure("Datei nicht zu oeffnen"); return; }
  rotateCsvIfNeeded(file.size());
  if (file.size() == 0)
    file.println("uptime_ms;epoch_s;valid;inside_c;outside_c;awning_c;pitch_mm;roll_mm;water_l;water_pct;battery_v;solar_w;shore_w;humidity_pct;dewpoint_c;battery_soc;pressure_hpa;co2_ppm");
  // Reale Zeit mitschreiben, sobald NTP sie liefert (0 = nur Uptime bekannt),
  // dazu ein Gueltigkeitsfeld: sonst ist beim Auswerten nicht unterscheidbar,
  // ob ein Wert gemessen oder nur ein Vorgabewert war.
  const time_t jetzt = time(nullptr);
  const long long epoch = jetzt > 1700000000 ? (long long)jetzt : 0;
  const int gueltig = t.sensorOnline ? 1 : 0;
  // Feuchte und Taupunkt mitschreiben: ohne sie laesst sich hinterher nicht
  // nachvollziehen, WARUM gewarnt wurde. Fehlt der Feuchtefuehler (BMP280),
  // bleiben beide Spalten leer statt "nan" - eine leere Zelle ist beim
  // Auswerten eindeutig, "nan" nicht.
  const float taupunkt = feuchte::taupunktC(isfinite(t.feuchteTempC) ? t.feuchteTempC : t.insideC, t.humidity);
  char feuchteSp[24], taupunktSp[24], batterySp[24], druckSp[24];
  if (isfinite(t.humidity)) snprintf(feuchteSp, sizeof(feuchteSp), "%.1f", t.humidity);
  else                      feuchteSp[0] = '\0';
  if (isfinite(taupunkt))   snprintf(taupunktSp, sizeof(taupunktSp), "%.2f", taupunkt);
  else                      taupunktSp[0] = '\0';
  if (t.batteryV > 1 && isfinite(t.batterySoc))
    snprintf(batterySp, sizeof(batterySp), "%.1f", t.batterySoc);
  else batterySp[0] = '\0';
  // Druck vor Ort (nicht auf Meereshoehe), damit die Wettertendenz nach einem Neustart
  // aus dem Protokoll weiterlaufen kann. Leer, wenn der Sensor keinen Druck liefert.
  if (isfinite(t.pressure) && t.pressure > 300.0F && t.pressure < 1100.0F && (t.sensorOnline || t.dispInsideOk))
    snprintf(druckSp, sizeof(druckSp), "%.1f", t.pressure);
  else druckSp[0] = '\0';
  char co2Sp[8];
  if (co2Gueltig(t)) snprintf(co2Sp, sizeof(co2Sp), "%u", static_cast<unsigned>(t.co2Ppm));
  else co2Sp[0] = '\0';
  // ANGEHAENGT, nicht eingeschoben: deviceLoadHistory() liest die Zeile mit einem
  // festen sscanf-Format ueber 13 Felder. Neue Spalten in der MITTE wuerden alles
  // dahinter verschieben - die Feuchte stuende dann als Nickwinkel im Diagramm,
  // und bei fehlendem Fuehler (leeres Feld) scheiterte die Zeile ganz. Am Ende
  // ueberliest sscanf sie einfach, alte Dateien und alter Code bleiben gueltig.
  // snprintf wird vom Compiler auf Anzahl und Typ der Argumente geprueft.
  // File::printf hat diese Pruefung nicht: ein fehlendes %.2f liess den
  // folgenden Float als %s-Zeiger lesen und loeste nach 30 s einen Absturz aus.
  char csvLine[320];
  const int lineLen = snprintf(csvLine, sizeof(csvLine),
      "%lu;%lld;%d;%.2f;%.2f;%.2f;%.2f;%.2f;%.2f;%.2f;%.2f;%.2f;%.2f;%s;%s;%s;%s;%s\n",
      millis(), epoch, gueltig, t.insideC, t.outsideC, t.awningC,
      t.pitchMm, t.rollMm, t.waterLiters, t.waterPercent, t.batteryV, t.solarW, t.shoreW,
      feuchteSp, taupunktSp, batterySp, druckSp, co2Sp);
  const size_t geschrieben = lineLen > 0 && static_cast<size_t>(lineLen) < sizeof(csvLine)
      ? file.write(reinterpret_cast<const uint8_t*>(csvLine), static_cast<size_t>(lineLen))
      : 0;
  file.close();
  // Schreibergebnis auswerten - vorher wurde es verworfen.
  if (geschrieben != static_cast<size_t>(lineLen)) {
    noteSdFailure("Messwertzeile nicht vollstaendig geschrieben");
    return;
  }
  g_sdFails = 0;
}

// Liest den letzten Abschnitt von /logs/current.csv, baut ~40 Chart-Punkte
// (Ringpuffer der jüngsten Messungen) + Aggregate (Min/Max, kWh, Wasser-Delta).
// Nur den Datei-Schwanz (~30 KB ≈ letzte Stunden) lesen, damit die Laufzeit
// unabhängig von der Dateigröße beschränkt bleibt.
bool deviceLoadHistory(HistoryData& out) {
  // Laeuft im loop()-Task, waehrend der Sensortask schreiben koennte. Der
  // Schreiber haelt die Sperre im schlimmsten Fall ~350 ms (FAT-Cluster), also
  // grosszuegiger warten - sonst bliebe der Verlaufs-Chart gelegentlich leer.
  SdLock sperre(800);
  if (!sperre) return false;
  out = HistoryData{};
  if (!sdOnline) return false;
  File f = SD.open("/logs/current.csv", FILE_READ);
  if (!f) return false;
  out.available = true;
  const size_t TAIL = 30000;
  const size_t sz = f.size();
  if (sz > TAIL) f.seek(sz - TAIL);
  f.readStringUntil('\n');  // Header bzw. angeschnittene Zeile verwerfen
  const int N = HISTORY_POINTS;
  long total = 0;
  long long letzteEpoch = 0;
  unsigned long letzteUptime = 0;
  bool ersteZeile = true;
  long long chartEpochRing[HISTORY_POINTS] = {};
  float inMin = 1e9F, inMax = -1e9F, outMin = 1e9F, outMax = -1e9F;
  double solarWh = 0, shoreWh = 0; float waterFirst = NAN, waterLast = 0;
  while (f.available()) {
    const String line = f.readStringUntil('\n');
    if (line.length() < 11) continue;
    unsigned long up; long long epoch; int gueltig;
    float inside, outside, awning, pitch, roll, water, waterpct, batt, solar, shore;
    // Neues Format (13 Spalten, mit Zeitstempel und Gueltigkeitsfeld) und das
    // alte (11 Spalten) werden beide gelesen - vorhandene Dateien bleiben
    // damit auswertbar.
    int n = sscanf(line.c_str(), "%lu;%lld;%d;%f;%f;%f;%f;%f;%f;%f;%f;%f;%f",
                   &up, &epoch, &gueltig, &inside, &outside, &awning, &pitch, &roll,
                   &water, &waterpct, &batt, &solar, &shore);
    if (n != 13) {
      epoch = 0; gueltig = 1;
      n = sscanf(line.c_str(), "%lu;%f;%f;%f;%f;%f;%f;%f;%f;%f;%f",
                 &up, &inside, &outside, &awning, &pitch, &roll, &water, &waterpct,
                 &batt, &solar, &shore);
      n = (n == 11) ? 13 : n;
    }
    if (n == 13 && gueltig) {
      // NaN nimmt an keinem Vergleich teil - ohne diese Pruefung blieben die
      // Startwerte stehen und wurden als Messwert ausgeliefert.
      if (isfinite(inside))  { if (inside < inMin) inMin = inside; if (inside > inMax) inMax = inside; }
      if (isfinite(outside)) { if (outside < outMin) outMin = outside; if (outside > outMax) outMax = outside; }
      // Echte Zeitdifferenz statt pauschaler 30 s: bei ausgefallener SD, im
      // Safe-Mode oder nach einem Neustart stimmen die 30 s nicht, und die
      // Energiesumme lief entsprechend daneben.
      // Jede Zeile steht fuer die Energie SEIT der vorigen Zeile. Die erste
      // Zeile des Ausschnitts hat keine Vorgaengerin und darf deshalb nichts
      // beitragen - der Altcode rechnete auch ihr ein volles Intervall an und
      // zaehlte damit systematisch eines zu viel.
      double dtStunden = ersteZeile ? 0.0 : (30.0 / 3600.0);   // sonst Rueckfall ohne Uhr
      ersteZeile = false;
      if (epoch > 0 && letzteEpoch > 0) {
        const long long delta = epoch - letzteEpoch;
        if (delta > 0 && delta < 900) dtStunden = delta / 3600.0;   // < 15 min = laufender Betrieb
        else if (delta >= 900) { ++out.gaps; dtStunden = 0; }        // Luecke: nichts dazurechnen
      }
      if (up < letzteUptime) { ++out.restarts; dtStunden = 0; }      // Uptime rueckwaerts = Neustart
      letzteUptime = up;
      if (epoch > 0) { if (!out.windowStartEpoch) out.windowStartEpoch = epoch; out.windowEndEpoch = epoch; letzteEpoch = epoch; }
      if (isfinite(solar)) solarWh += solar * dtStunden;
      if (isfinite(shore)) shoreWh += shore * dtStunden;
      if (isfinite(water)) { if (isnan(waterFirst)) waterFirst = water; waterLast = water; }
      const int slot = total % N;
      out.inside[slot] = inside; out.outside[slot] = outside; out.solar[slot] = solar; out.shore[slot] = shore; out.water[slot] = water;
      chartEpochRing[slot] = epoch;
      ++total;
    }
  }
  f.close();
  out.samples = total;
  if (total == 0) return true;  // Datei da, aber (noch) keine Datenzeilen
  out.count = total < N ? static_cast<int>(total) : N;
  // Ringpuffer chronologisch nach vorne umsortieren.
  if (total > N) {
    const int start = static_cast<int>(total % N);
    float ti[HISTORY_POINTS], to[HISTORY_POINTS], ts[HISTORY_POINTS], th[HISTORY_POINTS], tw[HISTORY_POINTS];
    for (int i = 0; i < N; ++i) { const int idx = (start + i) % N; ti[i] = out.inside[idx]; to[i] = out.outside[idx]; ts[i] = out.solar[idx]; th[i] = out.shore[idx]; tw[i] = out.water[idx]; }
    memcpy(out.inside, ti, sizeof(ti)); memcpy(out.outside, to, sizeof(to)); memcpy(out.solar, ts, sizeof(ts)); memcpy(out.shore, th, sizeof(th)); memcpy(out.water, tw, sizeof(tw));
  }
  // Nie ein Extremum ausliefern, das nur der Startwert ist.
  // Startzeitpunkt des Diagrammausschnitts (aeltester Punkt im Ring).
  if (total > 0) {
    const int firstSlot = total > N ? (int)(total % N) : 0;
    out.chartStartEpoch = chartEpochRing[firstSlot];
  }
  out.insideMin  = (inMin  <= inMax)  ? inMin  : NAN;
  out.insideMax  = (inMin  <= inMax)  ? inMax  : NAN;
  out.outsideMin = (outMin <= outMax) ? outMin : NAN;
  out.outsideMax = (outMin <= outMax) ? outMax : NAN;
  out.solarKwh = solarWh / 1000.0; out.shoreKwh = shoreWh / 1000.0; out.waterDelta = waterLast - waterFirst;
  return true;
}

// --- Wetter aus dem Luftdruck -----------------------------------------------
// Der Verlauf liegt im RAM und wird nur im loop()-Task gefuettert und gelesen.
// Nach einem Neustart wird er aus dem Protokoll nachgeladen (sobald die Uhr
// stimmt), sonst gaebe es nach jedem Neustart drei Stunden lang keine Tendenz.
static wetter::Druckverlauf g_druckVerlauf;
static bool g_druckVorgeladen = false;
static uint32_t g_wetterTickAt = 0;

static void wetterVorladen(int32_t jetztS) {
  const time_t jetzt = time(nullptr);
  if (jetzt < 1700000000) return;
  { SdLock sperre(300);
    if (!sperre || !sdOnline) return;          // spaeter noch einmal versuchen
    File f = SD.open("/logs/current.csv", FILE_READ);
    if (f) {
      const size_t TAIL = 60000;               // reicht fuer gut drei Stunden
      const size_t sz = f.size();
      if (sz > TAIL) f.seek(sz - TAIL);
      f.readStringUntil('\n');                 // Kopfzeile bzw. angeschnittene Zeile
      const long long von = (long long)jetzt - (wetter::Druckverlauf::kFensterS + 900), bis = (long long)jetzt + 60;
      while (f.available()) {
        const String line = f.readStringUntil('\n');
        historyparse::Zeile z;
        if (historyparse::lese(line.c_str(), von, bis, z) == historyparse::Ergebnis::Ok && std::isfinite(z.pressure))
          g_druckVerlauf.add(jetztS - static_cast<int32_t>((long long)jetzt - z.epoch), z.pressure);
      }
      f.close();
    }
  }
  g_druckVorgeladen = true;
}

// Aus loop() gerufen; arbeitet hoechstens alle 30 s.
void wetterTick() {
  const uint32_t nowMs = millis();
  if (g_wetterTickAt && nowMs - g_wetterTickAt < 30000) return;
  g_wetterTickAt = nowMs ? nowMs : 1;
  const int32_t jetztS = static_cast<int32_t>(nowMs / 1000);
  if (!g_druckVorgeladen) wetterVorladen(jetztS);
  const Telemetry t = snapshotTelemetry();
  if ((t.sensorOnline || t.dispInsideOk) && std::isfinite(t.pressure)) g_druckVerlauf.add(jetztS, t.pressure);
}

int deviceHoeheM() { return prefInt("hoeheM", wetter::kHoeheUnbekannt); }

bool deviceSetHoeheM(int meter) {
  if (meter == wetter::kHoeheUnbekannt) { displayPrefs.remove("hoeheM"); return true; }
  if (meter < wetter::kHoeheMin || meter > wetter::kHoeheMax) return false;
  displayPrefs.putInt("hoeheM", meter);
  return true;
}

WetterInfo deviceWetter() {
  WetterInfo w;
  const Telemetry t = snapshotTelemetry();
  w.hoeheM = deviceHoeheM();
  if ((t.sensorOnline || t.dispInsideOk) && std::isfinite(t.pressure) && t.pressure > 300.0F && t.pressure < 1100.0F) {
    w.stationHPa = t.pressure;
    w.meeresHPa = wetter::meereshoehe(t.pressure, w.hoeheM);
  }
  const wetter::Ergebnis e = g_druckVerlauf.bewerte(static_cast<int32_t>(millis() / 1000));
  w.tendenz = static_cast<uint8_t>(e.tendenz); w.dp3 = e.dp3; w.spanS = e.spanS;
  return w;
}

// --- Verlauf (24 Stunden / 7 Tage) ------------------------------------------
// Frueher las deviceLoadHistoryPeriod() beim Aufruf der Verlaufsseite alle Dateien
// der letzten Tage SYNCHRON im loop()-Task und wertete jede Zeile mit sscanf und
// einem String aus. Das dauerte bei sieben Tagen (rund 20 000 Zeilen, bis 4 MB)
// eine halbe bis ganze Minute - und weil loop() zugleich Touch, Anzeige und die
// Weboberflaeche bedient, stand in dieser Zeit alles. Jeder Tab-Wechsel las alles
// noch einmal.
// Jetzt: Die Auswertung laeuft in einem eigenen Task mit niedriger Prioritaet, liest
// in 2-KB-Bloecken und haelt die SD-Sperre nur fuer den einzelnen Block (der
// Protokollschreiber im Sensortask wartet nie lange), parst mit HistoryParse.h
// und legt das Ergebnis in einen Zwischenspeicher. Anzeige und Web fragen nur den
// Zwischenspeicher ab und kehren sofort zurueck.
struct HistEintrag {
  HistoryData daten;
  bool fertig = false;    // wurde mindestens einmal berechnet
  bool gueltig = false;   // und lieferte Daten
  uint32_t stand = 0;     // millis() der Berechnung
};
HistEintrag g_hist[2];                  // [0] = 24 Stunden, [1] = 7 Tage
SemaphoreHandle_t g_histMutex = nullptr;
volatile uint8_t g_histWunsch = 0;      // Bit 0 = 24 h, Bit 1 = 7 Tage angefordert
volatile bool g_histLaeuft = false;
volatile uint32_t g_histVersion = 0;    // zaehlt jede fertige Berechnung
constexpr uint32_t kHistFrischMs = 90000;

// Liest eine Datei blockweise und liefert Zeile fuer Zeile. Die SD-Sperre wird nur
// waehrend des einzelnen Lesens gehalten.
class ZeilenLeser {
 public:
  explicit ZeilenLeser(File& f) : f_(f) {}
  bool fehler() const { return fehler_; }
  // Naechste Zeile ohne Zeilenende oder nullptr am Ende der Datei. Der Zeiger gilt
  // bis zum naechsten Aufruf.
  char* naechste() {
    for (;;) {
      char* nl = static_cast<char*>(memchr(buf_ + pos_, '\n', len_ - pos_));
      if (nl) { *nl = '\0'; char* z = buf_ + pos_; pos_ = static_cast<size_t>(nl - buf_) + 1; return z; }
      const size_t rest = len_ - pos_;
      if (rest >= sizeof(buf_) - 1) { pos_ = len_ = 0; continue; }   // Zeile unsinnig lang: verwerfen
      memmove(buf_, buf_ + pos_, rest);
      pos_ = 0; len_ = rest;
      if (eof_) {
        if (!len_) return nullptr;
        buf_[len_] = '\0'; len_ = 0;
        return buf_;                       // letzte Zeile ohne Zeilenende
      }
      const size_t will = std::min<size_t>(kBlock, sizeof(buf_) - 1 - len_);
      size_t gelesen = 0; bool ok = false;
      for (int versuch = 0; versuch < 12 && !ok; ++versuch) {
        SdLock sperre(300);
        if (sperre) { gelesen = f_.read(reinterpret_cast<uint8_t*>(buf_ + len_), will); ok = true; }
        else vTaskDelay(pdMS_TO_TICKS(25));
      }
      if (!ok) { fehler_ = true; return nullptr; }
      if (gelesen == 0) eof_ = true; else len_ += gelesen;
      vTaskDelay(1);                       // dem Sensortask und dem WLAN Luft lassen
    }
  }
 private:
  static constexpr size_t kBlock = 2048;
  File& f_;
  char buf_[2304];
  size_t pos_ = 0, len_ = 0;
  bool eof_ = false, fehler_ = false;
};

// Rechnet den Verlauf aus. Laeuft im Verlaufs-Task, nie im loop()-Task.
bool historyBerechne(HistoryData& out, uint8_t days, uint32_t& zeilen) {
  out.~HistoryData(); new (&out) HistoryData();   // am Ort, ohne 1,6-KB-Zwischenobjekt auf dem Stapel
  zeilen = 0;
  if (days != 1 && days != 7) return false;
  const time_t now = time(nullptr);
  if (now <= 1700000000 || !sdOnline) return false;
  const long long span = static_cast<long long>(days) * 86400;
  const long long start = static_cast<long long>(now) - span;
  constexpr int N = HISTORY_POINTS;
  // static: nur der eine Verlaufs-Task rechnet; auf dem Stapel fuehrte das zum Ueberlauf.
  static float sums[9][N];
  static uint16_t counts[9][N];
  memset(sums, 0, sizeof(sums));
  memset(counts, 0, sizeof(counts));
  const int hoehe = deviceHoeheM();
  const bool aufMeer = hoehe != wetter::kHoeheUnbekannt;
  float pMin = INFINITY, pMax = -INFINITY;
  float cMin = INFINITY, cMax = -INFINITY;
  float waterFirst = NAN, waterLast = NAN;
  long long waterFirstAt = LLONG_MAX, waterLastAt = 0;
  float inMin = INFINITY, inMax = -INFINITY, awMin = INFINITY, awMax = -INFINITY;
  float outMin = INFINITY, outMax = -INFINITY, batMin = INFINITY, batMax = -INFINITY;
  double solarWh = 0, shoreWh = 0;

  auto scan = [&](File& file) {
    // Die Zeilen sind nach Zeit sortiert und hoechstens ~200 Byte lang, alle 30 s
    // eine. Ist die Datei groesser als das Fenster braucht, gleich ans Ende springen.
    const size_t noetig = static_cast<size_t>(span / 30 + 200) * 200;
    bool abgeschnitten = false;
    { SdLock sperre(800);
      if (sperre) {
        const size_t groesse = file.size();
        if (groesse > noetig) { file.seek(groesse - noetig); abgeschnitten = true; }
      } }
    ZeilenLeser leser(file);
    if (abgeschnitten) leser.naechste();   // angeschnittene erste Zeile verwerfen
    while (char* line = leser.naechste()) {
      historyparse::Zeile z;
      if (historyparse::lese(line, start, static_cast<long long>(now), z) != historyparse::Ergebnis::Ok) continue;
      float inside = z.inside, awning = z.awning, outside = z.outside, batterySoc = z.batterySoc;
      if (!isfinite(inside) || inside < -50 || inside > 80) inside = NAN;
      if (!isfinite(awning) || awning < -50 || awning > 80) awning = NAN;
      if (!isfinite(outside) || outside < -50 || outside > 80) outside = NAN;
      if (!isfinite(batterySoc) || batterySoc < 0 || batterySoc > 100) batterySoc = NAN;
      int bucket = static_cast<int>(((z.epoch - start) * N) / span);
      if (bucket >= N) bucket = N - 1;
      if (bucket < 0) continue;
      float druck = z.pressure;
      if (!isfinite(druck) || druck < 300.0F || druck > 1100.0F) druck = NAN;
      else if (aufMeer) druck = wetter::meereshoehe(druck, hoehe);
      if (isfinite(druck)) { pMin = fminf(pMin, druck); pMax = fmaxf(pMax, druck); }
      const float co2 = isfinite(z.co2) && z.co2 >= 300.0F && z.co2 <= 40000.0F ? z.co2 : NAN;
      if (isfinite(co2)) { cMin = fminf(cMin, co2); cMax = fmaxf(cMax, co2); }
      const float values[9] = {inside, awning, outside, batterySoc, z.water, z.solar, z.shore, druck, co2};
      for (int k = 0; k < 9; ++k) {
        if (!isfinite(values[k])) continue;
        sums[k][bucket] += values[k];
        if (counts[k][bucket] < UINT16_MAX) ++counts[k][bucket];
      }
      if (isfinite(inside)) { inMin = fminf(inMin, inside); inMax = fmaxf(inMax, inside); }
      if (isfinite(awning)) { awMin = fminf(awMin, awning); awMax = fmaxf(awMax, awning); }
      if (isfinite(outside)) { outMin = fminf(outMin, outside); outMax = fmaxf(outMax, outside); }
      if (isfinite(batterySoc)) { batMin = fminf(batMin, batterySoc); batMax = fmaxf(batMax, batterySoc); }
      if (isfinite(z.water)) {
        if (z.epoch < waterFirstAt) { waterFirstAt = z.epoch; waterFirst = z.water; }
        if (z.epoch > waterLastAt) { waterLastAt = z.epoch; waterLast = z.water; }
      }
      if (isfinite(z.solar)) solarWh += z.solar / 120.0;   // 30-s-Protokoll, Wh
      if (isfinite(z.shore)) shoreWh += z.shore / 120.0;
      if (!out.windowStartEpoch || z.epoch < out.windowStartEpoch) out.windowStartEpoch = z.epoch;
      if (z.epoch > out.windowEndEpoch) out.windowEndEpoch = z.epoch;
      ++out.samples;
      ++zeilen;
    }
  };

  // Dateinamen der betroffenen Archive in einem Zug sammeln (kurz unter der Sperre),
  // gelesen wird danach einzeln.
  String archive[16];
  int archivAnzahl = 0;
  { SdLock sperre(1500);
    if (!sperre) return false;
    File dir = SD.open("/logs");
    if (dir) {
      for (File f = dir.openNextFile(); f && archivAnzahl < 16; f = dir.openNextFile()) {
        const char* name = f.name();
        const char* base = strrchr(name, '/'); base = base ? base + 1 : name;
        int year, month, day;
        if (!f.isDirectory() && sscanf(base, "%4d-%2d-%2d", &year, &month, &day) == 3) {
          struct tm date = {}; date.tm_year = year - 1900; date.tm_mon = month - 1; date.tm_mday = day; date.tm_hour = 12;
          if (mktime(&date) >= start - 86400) archive[archivAnzahl++] = String("/logs/") + base;
        }
        f.close();
      }
      dir.close();
    } }
  for (int i = 0; i < archivAnzahl; ++i) {
    File f;
    { SdLock sperre(800); if (sperre) f = SD.open(archive[i].c_str(), FILE_READ); }
    if (!f) continue;
    out.available = true;
    scan(f);
    { SdLock sperre(800); if (sperre) f.close(); }
  }
  File current;
  { SdLock sperre(800); if (sperre) current = SD.open("/logs/current.csv", FILE_READ); }
  if (current) {
    out.available = true;
    scan(current);
    SdLock sperre(800); if (sperre) current.close();
  }
  if (!out.available) return false;
  if (!out.samples) return true;
  out.count = N;
  out.chartStartEpoch = start;
  for (int i = 0; i < N; ++i) {
    auto mean = [&](int k) { return counts[k][i] ? sums[k][i] / counts[k][i] : NAN; };
    out.inside[i] = mean(0); out.awning[i] = mean(1); out.outside[i] = mean(2);
    out.battery[i] = mean(3); out.water[i] = mean(4);
    out.solar[i] = mean(5); out.shore[i] = mean(6); out.pressure[i] = mean(7); out.co2[i] = mean(8);
  }
  out.pressureMin = isfinite(pMin) ? pMin : NAN; out.pressureMax = isfinite(pMax) ? pMax : NAN;
  out.pressureSeaLevel = aufMeer;
  out.co2Min = isfinite(cMin) ? cMin : NAN; out.co2Max = isfinite(cMax) ? cMax : NAN;
  out.insideMin = isfinite(inMin) ? inMin : NAN; out.insideMax = isfinite(inMax) ? inMax : NAN;
  out.awningMin = isfinite(awMin) ? awMin : NAN; out.awningMax = isfinite(awMax) ? awMax : NAN;
  out.outsideMin = isfinite(outMin) ? outMin : NAN; out.outsideMax = isfinite(outMax) ? outMax : NAN;
  out.batteryMin = isfinite(batMin) ? batMin : NAN; out.batteryMax = isfinite(batMax) ? batMax : NAN;
  out.waterDelta = isfinite(waterFirst) && isfinite(waterLast) ? waterLast - waterFirst : NAN;
  out.solarKwh = static_cast<float>(solarWh / 1000.0);
  out.shoreKwh = static_cast<float>(shoreWh / 1000.0);
  return true;
}

void historyTask(void*) {
  for (;;) {
    int i = -1;
    xSemaphoreTake(g_histMutex, portMAX_DELAY);
    const uint8_t wunsch = g_histWunsch;
    if (!wunsch) { g_histLaeuft = false; xSemaphoreGive(g_histMutex); break; }
    i = (wunsch & 1) ? 0 : 1;
    g_histWunsch = wunsch & ~(1u << i);
    xSemaphoreGive(g_histMutex);

    static HistoryData h;   // 1,6 KB; es laeuft immer nur ein Verlaufs-Task
    uint32_t zeilen = 0;
    const uint32_t t0 = millis();
    const bool ok = historyBerechne(h, i ? 7 : 1, zeilen);
    const uint32_t dauer = millis() - t0;
    xSemaphoreTake(g_histMutex, portMAX_DELAY);
    g_hist[i].daten = h;
    g_hist[i].fertig = true;
    g_hist[i].gueltig = ok && h.available;
    g_hist[i].stand = millis();
    xSemaphoreGive(g_histMutex);
    ++g_histVersion;
    sysLog(LogLevel::Info, "HIST", "Verlauf %s: %lu Zeilen in %lu ms im Hintergrund",
           i ? "7 Tage" : "24 Stunden", (unsigned long)zeilen, (unsigned long)dauer);
  }
  vTaskDelete(nullptr);
}

void historyAnfordern(uint8_t bit) {
  xSemaphoreTake(g_histMutex, portMAX_DELAY);
  g_histWunsch |= bit;
  if (!g_histLaeuft) {
    g_histLaeuft = true;
    if (xTaskCreatePinnedToCore(historyTask, "history", 12288, nullptr, 1, nullptr, 0) != pdPASS) {
      g_histLaeuft = false;
      g_histWunsch = 0;
    }
  }
  xSemaphoreGive(g_histMutex);
}

// Kehrt sofort zurueck. Liefert den Zwischenspeicher, auch wenn er schon etwas
// aelter ist, und stoesst bei Bedarf im Hintergrund eine neue Berechnung an.
// deviceHistoryVersion() aendert sich, sobald neue Werte vorliegen.
bool deviceLoadHistoryPeriod(HistoryData& out, uint8_t days) {
  out = HistoryData{};
  if (days != 1 && days != 7) return false;
  if (time(nullptr) <= 1700000000 || !sdOnline) return false;
  if (!g_histMutex) g_histMutex = xSemaphoreCreateMutex();   // nur aus loop() aufgerufen
  if (!g_histMutex) return false;
  const int i = days == 7 ? 1 : 0;
  xSemaphoreTake(g_histMutex, portMAX_DELAY);
  const bool gueltig = g_hist[i].gueltig;
  const bool veraltet = !g_hist[i].fertig || (millis() - g_hist[i].stand) > kHistFrischMs;
  if (gueltig) out = g_hist[i].daten;
  xSemaphoreGive(g_histMutex);
  if (veraltet) historyAnfordern(1u << i);
  return gueltig;
}

bool deviceHistoryLoading() { return g_histLaeuft || g_histWunsch; }
uint32_t deviceHistoryVersion() { return g_histVersion; }

void setup() {
  Serial.begin(115200); delay(100);
  Serial.printf("Smart Caravan Display %s, Resetgrund: %d\n",
                FIRMWARE_VERSION, static_cast<int>(esp_reset_reason()));
  displayPrefs.begin("display", false);
  deviceInitConfig();  // Config-Version pruefen/migrieren, Modul-Maske laden
  // Urlaubsstatus auch ohne erreichbaren Shelly sofort nach dem Boot anzeigen.
  // Der Zaehler selbst wird erst nach der naechsten echten Shelly-Abfrage aktualisiert.
  {
    Telemetry initial = snapshotTelemetry();
    initial.tripActive = prefBool("tripActive", isfinite(prefFloat("tripKwh", NAN)));
    initial.tripStartEpoch = prefUInt("tripStartAt", 0);
    initial.tripStopEpoch = prefUInt("tripStopAt", 0);
    if (!initial.tripActive) {
      const float basis = prefFloat("tripKwh", NAN);
      const float ende = prefFloat("tripStopKwh", NAN);
      if (isfinite(basis) && isfinite(ende) && ende > basis) initial.shoreKwhTrip = ende - basis;
    }
    publishTelemetry(initial);
  }
  // Einstellungsschutz einmalig in den RAM holen (die Middleware laeuft bei
  // jeder Anfrage, ein NVS-Zugriff pro Request waere unnoetige Last).
  g_webUser = "admin";
  loggingEnabled = prefBool("logging", true);
  g_webSalt = prefStr("webSalt", "");
  g_webHash = prefStr("webHash", "");
  {
    // Safe-Mode-Erkennung: Boot-Zaehler vor der Initialisierung optionaler
    // Module erhoehen; nach stabiler Laufzeit setzt loop() ihn wieder auf 0.
    const int bootCount = prefInt("bootCount", 0) + 1;
    displayPrefs.putInt("bootCount", bootCount);
    safeMode = bootCount >= kSafeModeBootThreshold;
    if (safeMode) sysLog(LogLevel::Error, "SYS",
                         "Safe-Mode nach %d schnellen Neustarts - BLE/Shelly aus", bootCount);
  }
  {
    Telemetry boot = snapshotTelemetry();
    boot.energyPricePerKwh = prefFloat("energyPrice", boot.energyPricePerKwh);
    boot.shoreConfigured = deviceShellyHost().length() > 0;
    publishTelemetry(boot);
  }
  displayOnline = board.begin();
  if (displayOnline) {
    i18nSetLanguage((uint8_t)deviceLanguage());   // vor dem Aufbau, damit alle Texte stimmen
    ui.begin();
    Serial.println("Display and LVGL: online");
    // Ab hier dauert der Hochlauf (BLE, WLAN, SD) noch etliche Sekunden. Statt
    // einer halbfertigen Oberflaeche das Logo zeigen und den Fortschritt
    // darunter mitschreiben.
    bootSplashShow();
  } else {
    Serial.println("Display initialization failed; network and web UI remain online");
  }

  // BLE-Controller VOR dem WLAN starten: Aktivieren des BT-Controllers nach
  // WiFi softAP/begin loest sonst die IDF-Koexistenz-Assertion (coex_enable ->
  // abort) aus. Dieselbe Reihenfolge wie beim Sensor-ESP.
  if (!safeMode) {
    const String sensorMac = prefStr("sensorMac", "");
    bootSplashStatus("Sensorverbindung wird gestartet ...");
    sensorLink.begin(sensorMac);
    phoneble::begin();   // Handy-Zugang ueber Bluetooth, siehe docs/HANDY-PROTOKOLL.md
    Serial.printf("BLE central started before Wi-Fi (target: %s)\n", sensorMac.length() ? sensorMac.c_str() : "erstes gefundenes");
    Serial.flush(); delay(80);
  }
  bootSplashStatus("WLAN wird gestartet ...");
  // Der eigene Zugangspunkt bleibt auch ohne externes WLAN und ohne
  // Konfigurationspasswort erreichbar. Letzteres sperrt nur die Web-Administration
  // (ausser beim Ausfall der Anzeige als Rettungsweg). Der Modus wird wegen der
  // BLE/WLAN-Koexistenz weiterhin nur hier beim Start gesetzt.
  WiFi.mode(WIFI_AP_STA);
  WiFi.setAutoReconnect(false);  // sonst zweite, unkontrollierte STA-Retry-Schleife
  // Modem-Sleep MUSS aktiv bleiben: Der ESP32-Koexistenz-Controller verlangt
  // ihn, solange WLAN und BLE gleichzeitig laufen. Ohne ihn bricht ppTask in
  // pm_set_sleep_type ab (wie beim Sensor-ESP dokumentiert).
  WiFi.setSleep(true);
  const IPAddress apIp(192, 168, 4, 1), apGateway(192, 168, 4, 1), apMask(255, 255, 255, 0);
  WiFi.softAPConfig(apIp, apGateway, apMask);
  const String apSsid = prefStr("apSsid", CARAVAN_AP_SSID);
  const String apPass = deviceApPassword();
  if (!deviceWebPasswordSet())
    sysLog(LogLevel::Warn, "WIFI", displayOnline
           ? "Web-Konfiguration gesperrt, bis lokal ein Passwort gesetzt ist"
           : "Anzeige nicht verfuegbar - Web-Konfiguration als Rettungsweg offen");
  g_apAktiv = WiFi.softAP(apSsid.c_str(), apPass.c_str());
  Serial.printf("Access Point: %s, SSID=%s, IP=%s\n", g_apAktiv ? "online" : "FAILED",
                apSsid.c_str(), WiFi.softAPIP().toString().c_str());
  {
    const String extSsid = prefStr("extSsid", EXTERNAL_WIFI_SSID);
    const String extPass = prefStr("extPass", EXTERNAL_WIFI_PASSWORD);
    if (extSsid.length()) {
      WiFi.begin(extSsid.c_str(), extPass.c_str());
      staTryCount = 1;
      // maintainWifiSta() erst nach dem ersten Verbindungsversuch nachfassen
      // lassen. Ohne diese Karenzzeit rief loop() sofort ein zweites
      // WiFi.begin() in den laufenden Aufbau hinein -> wifi:sta is connecting,
      // cannot set config / STA clear config failed! 0x3006.
      staNextTryAt = millis() + 10000;
      Serial.printf("External Wi-Fi: connecting to '%s'\n", extSsid.c_str());
    }
  }
  // Echte Uhrzeit per NTP (sobald das externe WLAN verbunden ist). Zeitzone
  // Deutschland inkl. Sommerzeit. Ermoeglicht spaeter die Auto-Abdunkelung.
  configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.google.com");
  warnz::begin();
  ladest::begin();
  checkliste::begin();
  ir::begin(); klimast::begin();
  beginWeb();
  // Sensor-Gateway (BLE) im Safe-Mode NICHT starten -> isoliert die haeufigste
  // Absturzursache; Display/AP/Web/Diagnose bleiben erreichbar.
  // MUSS vor dem Sensortask stehen: der greift ab dem ersten Durchlauf auf die
  // Karte zu und braucht die Sperre.
  bootSplashStatus("Speicherkarte wird eingebunden ...");
  g_sdMutex = xSemaphoreCreateMutex();
  if (!g_sdMutex) sysLog(LogLevel::Error, "SD", "Sperre nicht anlegbar - Karte bleibt aus");
  if (!safeMode) xTaskCreatePinnedToCore(sensorTask, "sensor-gateway", 12288, nullptr, 1, &sensorTaskHandle, 0);
  if (displayOnline && g_sdMutex) {
    SdLock sperre(2000);
    if (sperre) beginStorage();
  } else {
    sdOnline = false;
  }
  // Hochlauf durch: Startbildschirm abraeumen und die Oberflaeche freigeben.
  bootSplashStatus("Bereit");
  bootSplashFinish();
  otaFsReady = LittleFS.begin(false, "/littlefs", 10, "littlefs");
  if (!otaFsReady) sysLog(LogLevel::Warn, "OTA", "LittleFS nicht verfuegbar; Funkupdates aus");
  esp_ota_img_states_t otaState;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &otaState) == ESP_OK &&
      otaState == ESP_OTA_IMG_PENDING_VERIFY) {
    if (displayOnline && g_apAktiv && otaFsReady) {
      if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK)
        sysLog(LogLevel::Info, "OTA", "Neues Display-Image nach Start bestaetigt");
    } else {
      sysLog(LogLevel::Error, "OTA", "Startpruefung fehlgeschlagen; Rollback");
      esp_ota_mark_app_invalid_rollback_and_reboot();
    }
  }
}

void loop() {
  // LVGL vor und nach potenziell blockierender Web-/SD-Arbeit bedienen. So bleibt
  // Touch auch waehrend eines Browserzugriffs reaktionsfaehig.
  uint32_t startedAtUs = micros();
  if (displayOnline) board.service();
  recordMaxDuration(maxLvglUs, startedAtUs);
  if (displayOnline) innenSensorTick();   // Innen-Sensor am Display (nur wenn gewaehlt)
  wetterTick();                           // Druckverlauf fuer die Wettertendenz
  { static uint32_t warnTakt = 0;         // Warnliste, auch ohne Anzeige (Schnittstelle)
    if (millis() - warnTakt >= 1000) { warnTakt = millis(); warnz::tick(anzeigeTelemetry()); checkliste::tick(snapshotTelemetry()); } }
  { static uint32_t irTakt = 0; if (millis() - irTakt >= 50) { irTakt = millis(); ir::tick(anzeigeTelemetry()); klimast::tick(anzeigeTelemetry()); } }

  // Karte wieder anfahren, wenn der Sensortask es angefordert hat.
  // beginStorage() schaltet ueber den I2C-Portexpander, an dem auch der
  // Touchcontroller haengt - das gehoert in diesen Task, nicht in den anderen.
  if (displayOnline && g_sdReinitPending) {
    SdLock sperre(200);
    if (sperre) {
      g_sdReinitPending = false;
      sysLog(LogLevel::Info, "SD", "Neuer Initialisierungsversuch");
      beginStorage();
      // Scheitert der Versuch, muss der NAECHSTE eingeplant werden. Sonst gibt
      // das Geraet bis zum Neustart auf: g_sdRetryAt wurde beim Ausloesen auf 0
      // gesetzt, und logTelemetry() steigt bei !sdOnline sofort aus - es kommt
      // also nie wieder zu einem Schreibversuch, der den Fehlerpfad erneut
      // anstossen wuerde. Am Geraet nachgewiesen: nach dem ersten
      // fehlgeschlagenen Versuch blieb es still, auch als die Karte laengst
      // wieder steckte.
      if (!sdOnline) noteSdFailure("Karte weiterhin nicht erkannt");
    }
  }
  // SD-Anzeige nachfuehren: sdOnline wird seit dem Umzug der Protokollierung
  // auch im Sensortask gesetzt, LVGL darf aber nur von hier angefasst werden.
  { static int letzterSdZustand = -1;
    const int jetzt = sdOnline ? 1 : 0;
    if (displayOnline && jetzt != letzterSdZustand) {
      letzterSdZustand = jetzt;
      ui.setSdOnline(sdOnline);
    } }
  // Im Safe-Mode laeuft kein Sensortask. Dann muss loop() die Kartenarbeit
  // selbst erledigen, sonst gaebe es weder Messwertprotokoll noch Systemlog -
  // gerade im Fehlerfall braucht man beides am dringendsten. Die Ruckler sind
  // hier hinnehmbar: der Safe-Mode ist ein Notbetrieb.
  if (!sensorTaskHandle) {
    startedAtUs = micros();
    logTelemetry();
    if (sdOnline) { SdLock sperre(200); if (sperre) sysLogDrain(true); }
    else          { sysLogDrain(false); }
    recordMaxDuration(maxSdUs, startedAtUs);
  }

  startedAtUs = micros();
  server.handleClient();
  phoneble::pump();
  phoneble::warnStand(warnz::listenId(), warn::signatur(warnz::liste()),
                      static_cast<uint8_t>(warnz::liste().hoechsteOffen()));
  if (otaDisplayPending && static_cast<int32_t>(millis() - otaDisplayStartAt) >= 0)
    otaApplyDisplay();
  recordMaxDuration(maxWebUs, startedAtUs);
  if (apApplyPending && static_cast<int32_t>(millis() - apApplyAt) >= 0) {
    apApplyPending = false;
    // Ohne laufenden AP gibt es nichts neu zu starten - und der Weg hierher
    // fuehrt ohnehin nur ueber die Weboberflaeche, die dann unerreichbar ist.
    if (!g_apAktiv) {
      sysLog(LogLevel::Warn, "WIFI", "AP-Aenderung verworfen - der AP ist aus");
    } else {
      const bool ok = WiFi.softAP(pendingApSsid.c_str(), pendingApPass.c_str());
      sysLog(ok ? LogLevel::Info : LogLevel::Error, "WIFI", "AP neu gestartet: %s", pendingApSsid.c_str());
    }
  }
  if (g_restartAt && static_cast<int32_t>(millis() - g_restartAt) >= 0) {
    g_restartAt = 0;
    sysLogDrain(sdOnline);
    Serial.println("Neustart angefordert");
    Serial.flush();
    ESP.restart();
  }
  maintainWifiSta();  // externe Wiederverbindung begrenzen, AP bleibt aktiv
  // Stabile Laufzeit erreicht -> Boot-Zaehler zuruecksetzen (kein Safe-Mode beim
  // naechsten normalen Start). 20 s ohne Absturz gelten als stabil.
  static bool bootCleared = false;
  if (!bootCleared && millis() > 120000) { displayPrefs.putInt("bootCount", 0); bootCleared = true; }
  // Der Sensor liefert im Sekundentakt. Ein 1-s-UI-Takt verhindert doppelte
  // Komplettarbeit mit identischen Messwerten und halbiert die periodische Last.
  if (displayOnline && millis()-lastUiAt>1000) {
    startedAtUs = micros();
    ui.update(anzeigeTelemetry());
    recordMaxDuration(maxUiUs, startedAtUs);
    lastUiAt=millis();
  }

  if (displayOnline) ui.updateOta();   // Funkupdate-Vollbild (drosselt sich selbst auf 250 ms)

  startedAtUs = micros();
  if (displayOnline) board.service();
  recordMaxDuration(maxLvglUs, startedAtUs);

  if (millis()-lastDiagnosticAt>10000) {
    lv_mem_monitor_t mon; lvglMemMonitor(mon);   // liefert Nullen, wenn LVGL nicht laeuft
    // Framebuffer-Messwerte mit ausgeben (Phase 11)
    uint32_t fbF=0, fbFl=0, fbMax=0, fbAvg=0, fbSpaet=0;
    if (displayOnline) boardDisplayFbDiag(fbF, fbFl, fbMax, fbAvg, fbSpaet);
    Serial.printf("FB-Diag: frames=%lu flushes=%lu wechsel_max=%lu us wechsel_avg=%lu us spaete_schreibzugriffe=%lu\n",
                  (unsigned long)fbF, (unsigned long)fbFl, (unsigned long)fbMax,
                  (unsigned long)fbAvg, (unsigned long)fbSpaet);
    Serial.printf("Display heartbeat: LVGL=%s, AP clients=%u, heap=%u, lv_used=%u, lv_max=%u, lv_total=%u, perf_us[lvgl=%lu ui=%lu web=%lu sd=%lu]\n",
                  displayOnline ? "online" : "offline", WiFi.softAPgetStationNum(), ESP.getFreeHeap(),
                  (unsigned)(mon.total_size - mon.free_size), (unsigned)mon.max_used, (unsigned)mon.total_size,
                  static_cast<unsigned long>(maxLvglUs), static_cast<unsigned long>(maxUiUs),
                  static_cast<unsigned long>(maxWebUs), static_cast<unsigned long>(maxSdUs));
    maxLvglUs = maxUiUs = maxWebUs = maxSdUs = 0;
    lastDiagnosticAt=millis();
  }
  delay(2);
}
