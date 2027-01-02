#include "IrSteuerung.h"

#include <LittleFS.h>
#include <Preferences.h>
#include <esp32-hal-rmt.h>
#include <time.h>

namespace {
using irlogik::kMaxDauern;
constexpr uint32_t kTaktHz = 1000000;          // 1 us
constexpr uint16_t kEndeUs = 30000;            // so lange Ruhe = Telegramm zu Ende
constexpr uint32_t kLernZeitMs = 30000;
constexpr int kSymbole = kMaxDauern / 2 + 1;

Preferences g_pref;
bool g_offen = false;
ir::Modus g_modus = ir::Modus::Aus;
ir::Lernen g_lern = ir::Lernen::Ruhe;
int g_lernSlot = -1;
uint32_t g_lernSeit = 0;
bool g_rxAn = false, g_txAn = false;
uint32_t g_txSeit = 0;
rmt_data_t g_symbole[kSymbole];
size_t g_anzahlSymbole = 0;
uint16_t g_erste[kMaxDauern], g_zweite[kMaxDauern];
int g_nErste = 0;
uint16_t g_belegt = 0;                         // Bit je Befehl
int g_zuletzt = -1;
uint32_t g_zuletztEpoch = 0, g_ausSeit = 0;
bool g_ausGesendet = false;
irlogik::Beobachtung g_beob;
float g_leistung = NAN;
int g_bedarf = 1000, g_schwelle = 250, g_khz = 38;
uint32_t g_version = 0;

struct Kopf { uint32_t kennung; uint32_t traegerHz; uint32_t n; };
constexpr uint32_t kKennung = 0x31435249;      // "IRC1"

const char* const kNamen[ir::kVorgaben] = {
    "Aus", "K\xC3\xBChlen Stufe 1", "K\xC3\xBChlen Stufe 2", "K\xC3\xBChlen Stufe 3",
    "Heizen", "K\xC3\xBChlen Stufe 4", "L\xC3\xBC" "ften"};   // Reihenfolge wie klima::Befehl

String pfad(int slot) { return String("/ir/") + slot + ".bin"; }
String nameKey(int slot) { return String("n") + slot; }

// Gibt den Pin frei. In "Aus" bleibt er hochohmig; in "Senden" haelt der Pulldown die LED aus.
void pinRuhe() {
  if (g_rxAn || g_txAn) { rmtDeinit(ir::kPin); g_rxAn = g_txAn = false; }
  pinMode(ir::kPin, g_modus == ir::Modus::Senden ? INPUT_PULLDOWN : INPUT);
}

bool empfangStarten() {
  pinRuhe();
  if (!rmtInit(ir::kPin, RMT_RX_MODE, RMT_MEM_NUM_BLOCKS_4, kTaktHz)) return false;
  g_rxAn = true;
  rmtSetRxMaxThreshold(ir::kPin, kEndeUs);
  rmtSetRxMinThreshold(ir::kPin, 2);           // Stoerimpulse bis 2 us verwerfen (Hardware: max. ~3 us)
  g_anzahlSymbole = kSymbole;
  return rmtReadAsync(ir::kPin, g_symbole, &g_anzahlSymbole);
}

int dauern(uint16_t* out) {
  int n = 0;
  for (size_t i = 0; i < g_anzahlSymbole && n < kMaxDauern - 1; ++i) {
    if (!g_symbole[i].duration0) break;
    out[n++] = g_symbole[i].duration0;
    if (!g_symbole[i].duration1) break;
    out[n++] = g_symbole[i].duration1;
  }
  return n;
}

bool speichere(int slot, const uint16_t* d, int n) {
  if (!LittleFS.exists("/ir")) LittleFS.mkdir("/ir");
  File f = LittleFS.open(pfad(slot), FILE_WRITE);
  if (!f) return false;
  const Kopf k{kKennung, static_cast<uint32_t>(g_khz) * 1000U, static_cast<uint32_t>(n)};
  const bool ok = f.write(reinterpret_cast<const uint8_t*>(&k), sizeof(k)) == sizeof(k) &&
                  f.write(reinterpret_cast<const uint8_t*>(d), n * 2) == static_cast<size_t>(n) * 2;
  f.close();
  if (!ok) LittleFS.remove(pfad(slot));
  return ok;
}

int lade(int slot, uint16_t* d, uint32_t& hz) {
  File f = LittleFS.open(pfad(slot), FILE_READ);
  if (!f) return 0;
  Kopf k{};
  int n = 0;
  if (f.read(reinterpret_cast<uint8_t*>(&k), sizeof(k)) == sizeof(k) && k.kennung == kKennung &&
      k.n >= irlogik::kMinDauern && k.n <= kMaxDauern &&
      f.read(reinterpret_cast<uint8_t*>(d), k.n * 2) == static_cast<int>(k.n * 2)) {
    n = k.n; hz = k.traegerHz;
  }
  f.close();
  return n;
}

void merkeBelegt(int slot, bool an) {
  if (an) g_belegt |= (1u << slot); else g_belegt &= ~(1u << slot);
  if (g_offen) g_pref.putUShort("belegt", g_belegt);
  ++g_version;
}

void lernTakt() {
  if (g_lern != ir::Lernen::Erste && g_lern != ir::Lernen::Zweite) return;
  if (millis() - g_lernSeit > kLernZeitMs) { g_lern = ir::Lernen::Zeit; pinRuhe(); ++g_version; return; }
  if (!rmtReceiveCompleted(ir::kPin)) return;
  uint16_t* ziel = g_lern == ir::Lernen::Erste ? g_erste : g_zweite;
  const int n = dauern(ziel);
  if (n < irlogik::kMinDauern) {               // Stoerlicht: weiter lauschen
    if (!empfangStarten()) { g_lern = ir::Lernen::Fehler; pinRuhe(); ++g_version; }
    return;
  }
  if (g_lern == ir::Lernen::Erste) {
    g_nErste = n;
    g_lern = ir::Lernen::Zweite;
    g_lernSeit = millis();
    if (!empfangStarten()) g_lern = ir::Lernen::Fehler;
  } else if (irlogik::gleich(g_erste, g_nErste, g_zweite, n)) {
    irlogik::mitteln(g_erste, g_zweite, n);
    if (speichere(g_lernSlot, g_erste, n)) { merkeBelegt(g_lernSlot, true); g_lern = ir::Lernen::Gespeichert; }
    else g_lern = ir::Lernen::Fehler;
    pinRuhe();
  } else {
    g_lern = ir::Lernen::Abweichung;
    pinRuhe();
  }
  ++g_version;
}

}  // namespace

namespace ir {

void begin() {
  pinMode(kPin, INPUT);
  g_offen = g_pref.begin("ir", false);
  if (!g_offen) return;
  const uint8_t m = g_pref.getUChar("modus", 0);
  g_modus = m <= 2 ? static_cast<Modus>(m) : Modus::Aus;
  g_belegt = g_pref.getUShort("belegt", 0);
  g_zuletzt = g_pref.getChar("zuletzt", -1);
  g_bedarf = g_pref.getInt("bedarf", 1000);
  g_schwelle = g_pref.getInt("schwelle", 250);
  g_khz = g_pref.getInt("khz", 38);
  // War zuletzt "Aus", gilt die Sperre auch nach einem Neustart.
  if (g_zuletzt == kAus) { g_ausGesendet = true; g_ausSeit = millis(); }
  pinRuhe();   // nach dem Start wird nie von selbst gesendet
}

void tick(const Telemetry& t) {
  g_leistung = t.shoreOnline ? t.shoreW : NAN;
  g_beob.takt(millis(), g_leistung, static_cast<float>(g_schwelle));
  lernTakt();
  if (g_txAn && (rmtTransmitCompleted(kPin) || millis() - g_txSeit > 3000)) pinRuhe();
}

bool genutzt() {
  if (g_offen && g_pref.isKey("an")) return g_pref.getBool("an", false);
  return modus() != Modus::Aus || anzahlBelegt() > 0;
}

void setzeGenutzt(bool an) {
  if (g_offen) g_pref.putBool("an", an);
  if (!an) setzeModus(Modus::Aus);
}

Modus modus() { return g_modus; }
void setzeModus(Modus m) {
  if (m == g_modus) return;
  lernAbbruch();
  g_modus = m;
  if (g_offen) g_pref.putUChar("modus", static_cast<uint8_t>(m));
  pinRuhe();
  ++g_version;
}

bool belegt(int slot) { return slot >= 0 && slot < kAnzahl && (g_belegt & (1u << slot)); }
bool vorhanden(int slot) {
  if (slot < 0 || slot >= kAnzahl) return false;
  return slot < kVorgaben || (g_offen && g_pref.isKey(nameKey(slot).c_str()));
}
String name(int slot) {
  if (slot >= 0 && slot < kVorgaben) return kNamen[slot];
  if (!vorhanden(slot)) return "";
  return g_pref.getString(nameKey(slot).c_str(), "");
}
int anzahlBelegt() { int n = 0; for (int i = 0; i < kAnzahl; ++i) if (belegt(i)) ++n; return n; }

int neuerBefehl(const char* n) {
  if (!g_offen || !n || !*n || strlen(n) > 30) return -1;
  for (int i = kVorgaben; i < kAnzahl; ++i) {
    if (vorhanden(i)) continue;
    g_pref.putString(nameKey(i).c_str(), n);
    ++g_version;
    return i;
  }
  return -1;
}

void loesche(int slot) {
  if (slot < 0 || slot >= kAnzahl) return;
  if (LittleFS.exists(pfad(slot))) LittleFS.remove(pfad(slot));
  merkeBelegt(slot, false);
  if (slot >= kVorgaben && g_offen) g_pref.remove(nameKey(slot).c_str());
  if (g_zuletzt == slot && slot != kAus) { g_zuletzt = -1; if (g_offen) g_pref.putChar("zuletzt", -1); }
}

void lernStart(int slot) {
  if (g_modus != Modus::Anlernen || !vorhanden(slot)) return;
  g_lernSlot = slot;
  g_lern = Lernen::Erste;
  g_lernSeit = millis();
  if (!empfangStarten()) { g_lern = Lernen::Fehler; pinRuhe(); }
  ++g_version;
}
void lernAbbruch() {
  if (g_rxAn) pinRuhe();
  g_lern = Lernen::Ruhe;
}
Lernen lernStand() { return g_lern; }

Senden sende(int slot) {
  if (g_modus != Modus::Senden || g_txAn) return Senden::NichtBereit;
  if (!belegt(slot)) return Senden::Leer;
  if (slot != kAus && sperreRestMs()) return Senden::Gesperrt;
  uint32_t hz = 38000;
  const int n = lade(slot, g_erste, hz);
  if (!n) return Senden::Leer;
  size_t s = 0;
  for (int i = 0; i < n; i += 2, ++s) {
    g_symbole[s].level0 = 1; g_symbole[s].duration0 = g_erste[i];
    g_symbole[s].level1 = 0; g_symbole[s].duration1 = i + 1 < n ? g_erste[i + 1] : 1;
  }
  if (!rmtInit(kPin, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, kTaktHz)) return Senden::Fehler;
  g_txAn = true;
  g_txSeit = millis();
  if (!rmtSetCarrier(kPin, true, false, hz, 0.33F) || !rmtSetEOT(kPin, 0) ||
      !rmtWriteAsync(kPin, g_symbole, s)) { pinRuhe(); return Senden::Fehler; }

  g_zuletzt = slot;
  const time_t jetzt = time(nullptr);
  g_zuletztEpoch = jetzt > 1700000000 ? static_cast<uint32_t>(jetzt) : 0;
  if (g_offen) g_pref.putChar("zuletzt", static_cast<int8_t>(slot));
  if (slot == kAus) { g_ausGesendet = true; g_ausSeit = millis(); g_beob.abbrechen(); }
  else { g_ausGesendet = false; g_beob.start(millis(), g_leistung); }
  ++g_version;
  return Senden::Ok;
}

uint32_t sperreRestMs() { return irlogik::sperreRest(g_ausGesendet, millis() - g_ausSeit); }
int zuletzt() { return g_zuletzt; }
uint32_t zuletztEpoch() { return g_zuletztEpoch; }
irlogik::Reaktion reaktion() { return g_beob.stand; }

int bedarfW() { return g_bedarf; }
int reaktionW() { return g_schwelle; }
int traegerKHz() { return g_khz; }
void setzeBedarfW(int w) { g_bedarf = constrain(w, 200, 3500); if (g_offen) g_pref.putInt("bedarf", g_bedarf); ++g_version; }
void setzeReaktionW(int w) { g_schwelle = constrain(w, 50, 2000); if (g_offen) g_pref.putInt("schwelle", g_schwelle); ++g_version; }
void setzeTraegerKHz(int k) { g_khz = (k == 36 || k == 40 || k == 56) ? k : 38; if (g_offen) g_pref.putInt("khz", g_khz); ++g_version; }

uint32_t version() { return g_version; }

void loeschen() {
  lernAbbruch();
  for (int i = 0; i < kAnzahl; ++i) if (LittleFS.exists(pfad(i))) LittleFS.remove(pfad(i));
  if (g_offen) g_pref.clear();
}

}  // namespace ir
