// Prueft den Uebertragungskern gegen einen nachgebauten Sensor: Paketverlust,
// gestoerte Statuslesungen, volle Sendewarteschlange, Verbindungsabbruch und
// Sensorfehler. Der Sensor hier nimmt Pakete nur an, wenn der Versatz stimmt.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "OtaTransfer.h"
#include "BleLink.h"

static int fehler = 0;
static void pruefe(bool ok, const char* was) { if (!ok) { ++fehler; printf("  FEHLER: %s\n", was); } }

struct Sensor : ota::Link {
  std::vector<uint8_t> image, empfangen;
  int dropPercent = 0;          // Pakete gehen verloren
  int statusFailPercent = 0;    // Lesen schlaegt fehl
  int queueFullPercent = 0;     // Sendewarteschlange voll
  long disconnectAfterSends = -1;
  long sensorFailAfterSends = -1;
  long sends = 0;
  bool alive = true, failed = false, fileBad = false;
  unsigned long gesendetBytes = 0;

  bool connected() override { return alive; }
  bool sendAt(uint32_t offset, const uint8_t* data, size_t length) override {
    if (rand() % 100 < queueFullPercent) return false;   // nichts gesendet
    ++sends;
    gesendetBytes += length;
    if (disconnectAfterSends >= 0 && sends > disconnectAfterSends) alive = false;
    if (sensorFailAfterSends >= 0 && sends > sensorFailAfterSends) failed = true;
    if (rand() % 100 < dropPercent) return true;          // unterwegs verloren
    if (offset != empfangen.size()) return true;          // Luecke oder Duplikat: verwerfen
    empfangen.insert(empfangen.end(), data, data + length);
    return true;
  }
  bool readStatus(uint32_t& received, uint8_t& phase) override {
    if (rand() % 100 < statusFailPercent) return false;
    received = static_cast<uint32_t>(empfangen.size());
    phase = failed ? 4 : 2;
    return true;
  }
  bool readImage(uint32_t offset, uint8_t* out, size_t length) override {
    if (fileBad) return false;
    memcpy(out, image.data() + offset, length);
    return true;
  }
  void pauseMs(uint32_t) override {}
};

static Sensor neu(size_t groesse) {
  Sensor s;
  s.image.resize(groesse);
  for (size_t i = 0; i < groesse; ++i) s.image[i] = static_cast<uint8_t>((i * 31 + (i >> 8)) & 0xFF);
  return s;
}

static void lauf(const char* name, Sensor& s, ota::Result erwartet, bool inhaltGleich) {
  ota::Config cfg; ota::Stats st;
  const ota::Result r = ota::sendImage(s, static_cast<uint32_t>(s.image.size()), cfg, st);
  if (r != erwartet) { ++fehler; printf("  FEHLER %s: Ergebnis %d statt %d\n", name, (int)r, (int)erwartet); return; }
  if (inhaltGleich) pruefe(s.empfangen == s.image, name);
  printf("  %-34s Fenster %u, wiederholt %lu Byte, Statuswiederholungen %u\n", name, (unsigned)st.rounds,
         (unsigned long)st.lostBytes, (unsigned)st.statusRetries);
}

int main() {
  srand(4711);
  const size_t gross = 1200 * 1024 + 123;   // so gross wie ein Sensor-Image, krumme Laenge

  { Sensor s = neu(gross); lauf("ungestoert", s, ota::Result::Ok, true);
    pruefe(s.gesendetBytes == gross, "ungestoert: kein Byte doppelt gesendet"); }
  { Sensor s = neu(gross); s.dropPercent = 3;  lauf("3 % Paketverlust", s, ota::Result::Ok, true); }
  { Sensor s = neu(gross); s.dropPercent = 15; lauf("15 % Paketverlust", s, ota::Result::Ok, true); }
  { Sensor s = neu(gross); s.statusFailPercent = 40; lauf("40 % Statuslesefehler", s, ota::Result::Ok, true); }
  { Sensor s = neu(gross); s.queueFullPercent = 60; lauf("60 % Warteschlange voll", s, ota::Result::Ok, true); }
  { Sensor s = neu(gross); s.dropPercent = 5; s.statusFailPercent = 20; s.queueFullPercent = 30;
    lauf("alles zusammen", s, ota::Result::Ok, true); }
  { Sensor s = neu(177);  lauf("kleiner als ein Paket", s, ota::Result::Ok, true); }
  { Sensor s = neu(176);  lauf("genau ein Paket", s, ota::Result::Ok, true); }
  { Sensor s = neu(176 * 12 * 3); lauf("genau drei Fenster", s, ota::Result::Ok, true); }
  { Sensor s = neu(gross); s.disconnectAfterSends = 1000; lauf("Verbindung bricht ab", s, ota::Result::ConnectionLost, false); }
  { Sensor s = neu(gross); s.sensorFailAfterSends = 500; lauf("Sensor meldet Fehler", s, ota::Result::SensorFailed, false); }
  { Sensor s = neu(gross); s.dropPercent = 100; lauf("nichts kommt an", s, ota::Result::Stalled, false); }
  { Sensor s = neu(gross); s.statusFailPercent = 100; lauf("Status nie lesbar", s, ota::Result::StatusMissing, false); }
  { Sensor s = neu(gross); s.queueFullPercent = 100; lauf("Warteschlange dauerhaft voll", s, ota::Result::SendBlocked, false); }
  { Sensor s = neu(gross); s.fileBad = true; lauf("Paketdatei kaputt", s, ota::Result::FileError, false); }

  // Ein Sensor, der einen unmoeglichen Stand meldet (mehr als gesendet), darf nicht
  // als Fortschritt gelten.
  { struct Luegner : Sensor { bool readStatus(uint32_t& r, uint8_t& p) override { r = 0x7FFFFFFF; p = 2; return true; } };
    Luegner s; s.image.assign(5000, 1); lauf("unplausibler Stand", s, ota::Result::SensorFailed, false); }

  // Verlust darf den Aufwand nicht ausufern lassen: bei 5 % Verlust hoechstens ~2x Daten
  { Sensor s = neu(gross); s.dropPercent = 5;
    ota::Config cfg; ota::Stats st; ota::sendImage(s, (uint32_t)gross, cfg, st);
    pruefe(s.empfangen == s.image, "5 %: Inhalt");
    pruefe(s.gesendetBytes < gross * 3, "5 %: Mehraufwand begrenzt");
    printf("  5 %% Verlust: %.2fx Datenmenge\n", (double)s.gesendetBytes / gross); }

  // Versatzpruefung des Sensors
  pruefe(otaOffsetVerdict(0, 0) == OTA_AT_ACCEPT, "Versatz 0 bei 0 angenommen");
  pruefe(otaOffsetVerdict(1760, 1760) == OTA_AT_ACCEPT, "genau der naechste");
  pruefe(otaOffsetVerdict(1584, 1760) == OTA_AT_DUPLICATE, "Wiederholung verworfen");
  pruefe(otaOffsetVerdict(1936, 1760) == OTA_AT_GAP, "Luecke verworfen");
  pruefe(otaOffsetVerdict(0xFFFFFFFFu, 0) == OTA_AT_GAP, "unsinniger Versatz verworfen");

  if (fehler == 0) printf("  test_ota_transfer: alle Pruefungen bestanden\n");
  return fehler ? 1 : 0;
}
