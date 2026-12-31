// Ablauf des CO2-Sensors (Co2Machine.h) mit einem nachgebildeten Bus.
#include <cstdio>
#include "Co2Machine.h"

static int fehler = 0;
#define PRUEFE(bed) do { if (!(bed)) { std::printf("FEHLER Zeile %d: %s\n", __LINE__, #bed); ++fehler; } } while (0)

struct Bus {
  bool da = false, bereit = true, frcOk = true, ascGesetzt = false;
  int suchen = 0, starts = 0;
  uint16_t wert = 800;
  uint32_t druck = 0;
  bool probe() { ++suchen; return da; }
  bool stop() { return da; }
  bool start(bool asc) { ascGesetzt = asc; ++starts; return da; }
  bool dataReady(bool& r) { r = bereit; return da; }
  bool read(uint16_t& p) { p = wert; return da; }
  void pressure(uint32_t pa) { druck = pa; }
  bool frcSend(uint16_t) { return da; }
  bool frcRead() { return frcOk; }
  void found() {}
  void missing() {}
};

int main() {
  Bus bus;
  co2::Machine<Bus> m(bus);
  BleCo2 r;
  uint32_t t = 1000;
  auto lauf = [&](uint32_t ms) { for (uint32_t i = 0; i < ms; i += 100) { t += 100; m.tick(t, 950.0F); } };

  m.begin(false, true, t);
  lauf(125000);
  m.report(t, r);
  PRUEFE(r.state == CO2_STATE_MISSING && bus.suchen == 3 && r.ageS == 0xFFFF);   // alle 60 s
  m.calibrate(425, t);
  m.report(t, r);
  PRUEFE(r.result == CO2_RESULT_NO_SENSOR);

  bus.da = true;              // spaeter angesteckt
  lauf(65000);
  m.report(t, r);
  PRUEFE(r.state == CO2_STATE_READY && r.ppm == 800 && bus.ascGesetzt && bus.druck == 95000);

  m.calibrate(425, t);        // erst nach 3 Minuten erlaubt
  m.report(t, r);
  PRUEFE(r.result == CO2_RESULT_TOO_EARLY);
  lauf(180000);
  m.calibrate(425, t);
  lauf(1200);
  m.report(t, r);
  PRUEFE(r.result == CO2_RESULT_OK && r.lastCmd == BLE_CMD_CO2_CALIBRATE);

  bus.da = false;             // abgezogen
  lauf(40000);
  m.report(t, r);
  PRUEFE(r.state == CO2_STATE_ERROR && r.ppm == 0);

  m.configure(true, true, t);
  m.report(t, r);
  PRUEFE(r.state == CO2_STATE_OFF && r.mode == 1);
  const int s = bus.suchen;
  lauf(130000);
  PRUEFE(bus.suchen == s);    // aus = keine Suche
  bus.da = true;
  m.configure(false, false, t);
  lauf(10000);
  m.report(t, r);
  PRUEFE(r.state == CO2_STATE_READY && !bus.ascGesetzt);

  if (fehler) { std::printf("%d Fehler\n", fehler); return 1; }
  std::printf("CO2-Ablauf: alles in Ordnung\n");
  return 0;
}
