// Prueft den Gas-Bericht, den das Display aus selbst mitgelesenen Rundrufen baut.
#include <cstdio>
#include <cmath>
#include "GasBericht.h"

static int fehler = 0;
static void pruefe(bool ok, const char* was) {
  if (!ok) { ++fehler; printf("  FEHLER: %s\n", was); }
}
static void nahe(const char* was, float ist, float soll, float tol) {
  if (!(fabsf(ist - soll) <= tol)) { ++fehler; printf("  FEHLER %s: %.3f, erwartet %.3f (+-%.3f)\n", was, ist, soll, tol); }
}

int main() {
  const uint8_t mac[6] = {0xAA, 0xBB, 0xCC, 0x11, 0x22, 0x33};

  // --- Mopeka: Hardware 0x03, 90/32 = 2,81 V, 15 Grad (Rohwert 55), Laufzeit 861, Qualitaet 3
  uint8_t paket[12] = {0x59, 0x00, 0x03, 90, 55, 0x5D, 0xC3, 0, 0, 0, 0, 0};
  mopeka::State m;
  m.setTarget(mac);
  gasbericht::Kalibrierung k; k.leerMm = 25; k.vollMm = 346; k.fuellKg = 11;
  BleGasReport g;

  gasbericht::mopeka(m.snapshot(1000), true, k, g);   // noch nichts gehoert
  pruefe(g.source == GAS_SRC_MOPEKA, "Quelle Mopeka");
  pruefe((g.flags & GAS_FLAG_PAIRED) && !(g.flags & GAS_FLAG_SEEN) && !(g.flags & GAS_FLAG_VALID), "zugeordnet, nicht gehoert");
  pruefe(g.ageS == 0xFFFF && std::isnan(g.percent), "kein Wert vor dem ersten Paket");

  pruefe(m.feed(mac, paket, sizeof(paket), -72, 2000), "Paket angenommen");
  gasbericht::mopeka(m.snapshot(5000), true, k, g);
  pruefe(g.flags & GAS_FLAG_VALID, "gueltig nach gutem Paket");
  nahe("Hoehe", g.heightMm, 345.8F, 0.6F);
  nahe("Prozent", g.percent, 99.9F, 0.5F);
  nahe("kg", g.kg, 11.0F * g.percent / 100.0F, 0.01F);
  pruefe(g.quality == 3 && g.rssi == -72, "Qualitaet und RSSI");
  pruefe(g.tempC == 15, "Temperatur 15");
  nahe("Batterie mV", static_cast<float>(g.sensorMilliV), 2812.0F, 2.0F);
  pruefe(g.ageS == 3, "Alter 3 s");

  // ohne Kalibrierung: Hoehe ja, Prozent nein
  gasbericht::Kalibrierung unkal;
  gasbericht::mopeka(m.snapshot(5000), true, unkal, g);
  pruefe((g.flags & GAS_FLAG_VALID) && !(g.flags & GAS_FLAG_CALIBRATED), "unkalibriert");
  pruefe(std::isnan(g.percent) && std::isnan(g.kg), "kein Prozentwert ohne leer/voll");

  // schlechte Qualitaet wird verworfen, der alte Wert bleibt (Alter waechst)
  uint8_t schlecht[12] = {0x59, 0x00, 0x03, 90, 55, 0x5D, 0x43, 0, 0, 0, 0, 0};   // Qualitaet 1
  m.feed(mac, schlecht, sizeof(schlecht), -80, 9000);
  gasbericht::mopeka(m.snapshot(12000), true, k, g);
  pruefe(g.quality == 1, "Qualitaet des letzten Pakets");
  pruefe(g.ageS == 10, "Alter zaehlt seit der letzten GUTEN Messung");
  nahe("Hoehe bleibt", g.heightMm, 345.8F, 0.6F);

  // fremder Sensor wird ignoriert
  const uint8_t fremd[6] = {1, 2, 3, 4, 5, 6};
  pruefe(!m.feed(fremd, paket, sizeof(paket), -50, 13000), "fremde Adresse abgelehnt");

  // nach 31 Minuten ohne gutes Paket: keine Daten
  gasbericht::mopeka(m.snapshot(2000 + 31UL * 60UL * 1000UL), true, k, g);
  pruefe(!(g.flags & GAS_FLAG_VALID), "veraltet nach 30 Minuten");

  // --- Senso4s
  senso4s::State s;
  s.setTarget(mac);
  gasbericht::senso4s(s.snapshot(100), true, 11.0F, g);
  pruefe(g.source == GAS_SRC_SENSO4S && (g.flags & GAS_FLAG_PAIRED) && !(g.flags & GAS_FLAG_SEEN), "Senso4s nichts gehoert");
  senso4s::Reading r;
  r.plus = true; r.usage = 3; r.warn = 2; r.status = senso4s::Status::Ok;
  r.levelValid = true; r.percent = 62; r.batteryPct = 80;
  s.feed(r, -68, 1000);
  gasbericht::senso4s(s.snapshot(4000), true, 11.0F, g);
  pruefe(g.flags & GAS_FLAG_VALID, "Senso4s gueltig");
  nahe("Senso4s Prozent", g.percent, 62.0F, 0.01F);
  nahe("Senso4s kg", g.kg, 6.82F, 0.01F);
  pruefe(g.sensorMilliV == 80, "Batterie in Prozent");
  pruefe((g.hardwareId & 0x07) == 3 && (g.hardwareId & 0x08) && ((g.hardwareId >> 4) & 0x07) == 2, "Nutzung, PLUS, Warnbits");
  pruefe(g.ageS == 3 && g.rssi == -68, "Alter und RSSI");
  gasbericht::senso4s(s.snapshot(4000), true, NAN, g);
  pruefe(std::isnan(g.kg) && std::isfinite(g.percent), "ohne Gasmenge keine kg, Prozent bleibt");
  gasbericht::senso4s(s.snapshot(100000 + senso4s::kTimeoutMs), true, 11.0F, g);
  pruefe(!(g.flags & GAS_FLAG_VALID), "Senso4s veraltet");

  if (fehler) { printf("test_gasbericht: %d Fehler\n", fehler); return 1; }
  printf("test_gasbericht: ok\n");
  return 0;
}
