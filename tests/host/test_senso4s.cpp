// Prueft die Senso4s-Auswertung (sensor-esp/include/Senso4sDecode.h) OHNE Sensor.
// Die Erwartungswerte sind von Hand gerechnet (siehe Kommentare), nicht aus dem
// Code abgeleitet. Aufbau der Pakete laut Protokoll v1.0 in der Beschreibung des
// Projekts ksanislo/senso4s_ble.
#include <cstdio>
#include <cstring>
#include <cmath>
#include "Senso4sDecode.h"

static int fehler = 0;
#define PRUEFE(bed, was) do { if (bed) printf("  ok  %s\n", was); \
  else { printf("  FEHLER %s  (Zeile %d)\n", was, __LINE__); ++fehler; } } while (0)
static bool nahe(float a, float b, float tol) { return fabsf(a - b) <= tol; }

// 14 Byte wie NimBLE sie liefert: ID little endian + 12 Nutzbytes.
static void paket(uint8_t out[14], uint16_t id, uint8_t flags, uint8_t level, uint8_t battery,
                  const uint8_t mac[6]) {
  const uint8_t p[14] = {static_cast<uint8_t>(id & 0xFF), static_cast<uint8_t>(id >> 8),
                         flags, level, 0x00, 0x00, battery, 0x00,
                         mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]};
  memcpy(out, p, 14);
}

int main() {
  using namespace senso4s;
  const uint8_t mac[6] = {0xAA, 0xBB, 0xCC, 0x11, 0x22, 0x33};
  const uint8_t macRueck[6] = {0x33, 0x22, 0x11, 0xCC, 0xBB, 0xAA};
  uint8_t p[14];
  Reading r;

  // --- BASIC, Camping, 64 %, Batterie 90 % --------------------------------------
  // Byte 0: 0x82 = oberes Halbbyte 8 (BASIC), unteres 2 (Camping)
  // Byte 1: 0x40 = 64, Byte 4 (Nutzbytes) = 0x5A = 90
  paket(p, 0x09CC, 0x82, 0x40, 0x5A, mac);
  PRUEFE(decode(p, 14, nullptr, false, r) == Result::Ok, "BASIC-Paket dekodiert (ID 0x09CC)");
  PRUEFE(!r.plus && r.usage == 2 && r.warn == 0, "BASIC, Camping, keine Warnbits");
  PRUEFE(r.status == Status::Ok && r.levelValid && r.percent == 64, "64 %");
  PRUEFE(r.batteryPct == 90, "Batterie 90 %");
  PRUEFE(memcmp(r.mac, mac, 6) == 0, "MAC aus dem Paket");

  // --- PLUS, Caravanning, Neigungswarnung, 55 %, Batterie 100 % ------------------
  // Byte 0: 0x23 = oberes Halbbyte 2 (PLUS, Bit 2 = Neigung), unteres 3 (Caravanning)
  paket(p, 0x09CC, 0x23, 0x37, 0x64, mac);
  PRUEFE(decode(p, 14, nullptr, false, r) == Result::Ok && r.plus && r.usage == 3, "PLUS, Caravanning");
  PRUEFE(r.warn == kWarnIncline, "Neigungswarnung (Bit 2)");
  PRUEFE(r.percent == 55 && r.batteryPct == 100, "55 %, Batterie 100 %");
  paket(p, 0x09CC, 0x43, 0x37, 0x64, mac);          // 0x4 = Bewegung
  decode(p, 14, nullptr, false, r);
  PRUEFE(r.warn == kWarnMotion, "Bewegungswarnung (Bit 4)");
  paket(p, 0x09CC, 0x13, 0x37, 0x64, mac);          // 0x1 = Temperatur
  decode(p, 14, nullptr, false, r);
  PRUEFE(r.warn == kWarnTemperature, "Temperaturwarnung (Bit 1)");

  // --- BASIC hat keine Warnbits und kein Caravanning -----------------------------
  paket(p, 0x09CC, 0x83, 0x10, 0x50, mac);          // BASIC mit Modus 3
  decode(p, 14, nullptr, false, r);
  PRUEFE(!r.plus && r.usage == 5 && r.warn == 0, "BASIC mit Modus 3 wird Haushalt");

  // --- Sonderwerte im Fuellstandbyte ----------------------------------------------
  paket(p, 0x09CC, 0x85, 0xFF, 0x50, mac);
  PRUEFE(decode(p, 14, nullptr, false, r) == Result::Ok && r.status == Status::NotReady && !r.levelValid,
         "0xFF = Nullabgleich fehlt");
  paket(p, 0x09CC, 0x85, 0xFE, 0x00, mac);
  decode(p, 14, nullptr, false, r);
  PRUEFE(r.status == Status::BatteryEmpty && !r.levelValid, "0xFE = Batterie leer");
  paket(p, 0x09CC, 0x85, 0xFC, 0x50, mac);
  decode(p, 14, nullptr, false, r);
  PRUEFE(r.status == Status::SetupError && !r.levelValid, "0xFC = Einrichtungsfehler");
  paket(p, 0x09CC, 0x03, 0xF3, 0x50, mac);          // PLUS, Anlaufwarnung 3 = Temperatur + Neigung
  decode(p, 14, nullptr, false, r);
  PRUEFE(r.status == Status::Startup && !r.levelValid && r.warn == (kWarnTemperature | kWarnIncline),
         "0xF3 = Anlaufwarnung Temperatur + Neigung");
  paket(p, 0x09CC, 0x85, 0x65, 0x50, mac);         // 101: nicht erlaubt
  decode(p, 14, nullptr, false, r);
  PRUEFE(r.status == Status::Unknown && !r.levelValid, "101 ist kein Fuellstand");
  paket(p, 0x09CC, 0x85, 0x00, 0x50, mac);
  decode(p, 14, nullptr, false, r);
  PRUEFE(r.levelValid && r.percent == 0, "0 % ist gueltig (leer)");
  paket(p, 0x09CC, 0x85, 0x64, 0xC8, mac);         // Batterie 200 -> auf 100 begrenzt
  decode(p, 14, nullptr, false, r);
  PRUEFE(r.percent == 100 && r.batteryPct == 100, "100 %, Batterie ueber 100 wird begrenzt");

  // --- Fremde Pakete -------------------------------------------------------------
  paket(p, 0x004C, 0x82, 0x40, 0x5A, mac);          // Apple
  PRUEFE(decode(p, 14, nullptr, false, r) == Result::WrongId, "fremde Hersteller-ID abgelehnt");
  PRUEFE(decode(p, 13, nullptr, false, r) == Result::WrongId, "ID wird vor der Laenge geprueft");
  paket(p, 0x09CC, 0x82, 0x40, 0x5A, mac);
  PRUEFE(decode(p, 13, nullptr, false, r) == Result::WrongLength, "zu kurz");
  PRUEFE(decode(p, 1, nullptr, false, r) == Result::WrongLength && decode(nullptr, 14, nullptr, false, r) == Result::WrongLength,
         "leer und Nullzeiger");
  // Ein Mopeka (ID 0x0059, nur 12 Byte) darf nie als Senso4s durchgehen.
  const uint8_t mopeka[12] = {0x59, 0x00, 0x03, 0x60, 0x3C, 0xE8, 0xC3, 1, 2, 3, 4, 5};
  PRUEFE(decode(mopeka, 12, mac, true, r) == Result::WrongLength, "Mopeka-Paket (12 Byte) wird abgelehnt");

  // --- Mehrdeutige Nordic-ID 0x0059 ---------------------------------------------
  paket(p, 0x0059, 0x82, 0x40, 0x5A, mac);
  PRUEFE(decode(p, 14, nullptr, false, r) == Result::NotSenso4s, "0x0059 ohne Adresse und Namen: abgelehnt");
  PRUEFE(decode(p, 14, mac, false, r) == Result::Ok && r.percent == 64, "0x0059, MAC passt vorwaerts: angenommen");
  PRUEFE(decode(p, 14, macRueck, false, r) == Result::Ok, "0x0059, MAC passt rueckwaerts: angenommen");
  const uint8_t anderer[6] = {1, 2, 3, 4, 5, 6};
  PRUEFE(decode(p, 14, anderer, false, r) == Result::NotSenso4s, "0x0059, fremde Absenderadresse: abgelehnt");
  PRUEFE(decode(p, 14, anderer, true, r) == Result::Ok, "0x0059, Name SENSO4S: angenommen");
  paket(p, 0x0059, 0x00, 0x40, 0x5A, mac);          // Modus 0 gibt es nicht
  PRUEFE(decode(p, 14, mac, false, r) == Result::NotSenso4s, "0x0059, Modus 0: abgelehnt");
  paket(p, 0x0059, 0x82, 0x40, 0x96, mac);          // Batterie 150
  PRUEFE(decode(p, 14, mac, false, r) == Result::NotSenso4s, "0x0059, Batterie 150: abgelehnt");
  paket(p, 0x0059, 0x82, 0xAB, 0x5A, mac);          // 0xAB ist kein erlaubter Fuellstandbyte
  PRUEFE(decode(p, 14, mac, false, r) == Result::NotSenso4s, "0x0059, Fuellstandbyte 0xAB: abgelehnt");

  // --- Konfiguration --------------------------------------------------------------
  // 10,00 kg = 1000 = 0x03E8 -> E8 03; 11,00 kg = 1100 = 0x044C -> 4C 04; Modus 5
  Config c; c.emptyKg = 10.0F; c.capacityKg = 11.0F; c.usage = 5;
  uint8_t b[5];
  buildConfig(c, b);
  const uint8_t soll[5] = {0xE8, 0x03, 0x4C, 0x04, 0x05};
  PRUEFE(memcmp(b, soll, 5) == 0, "Konfiguration: E8 03 4C 04 05");
  Config c2;
  PRUEFE(parseConfig(b, 5, c2) && nahe(c2.emptyKg, 10.0F, 0.001F) && nahe(c2.capacityKg, 11.0F, 0.001F) && c2.usage == 5,
         "Konfiguration zurueckgelesen");
  PRUEFE(!parseConfig(b, 4, c2) && !parseConfig(nullptr, 5, c2), "Konfiguration: falsche Laenge abgelehnt");
  c.emptyKg = 7.35F; buildConfig(c, b);              // 7,35 * 100 = 734,99997 -> muss 735 werden
  PRUEFE(b[0] == 0xDF && b[1] == 0x02, "7,35 kg wird 735 (gerundet, nicht abgeschnitten)");   // 735 = 0x02DF
  PRUEFE(configValid(10.0F, 11.0F, 5), "gueltige Konfiguration");
  PRUEFE(!configValid(2.9F, 11.0F, 5) && !configValid(45.1F, 11.0F, 5), "Leergewicht nur 3 bis 45 kg");
  PRUEFE(configValid(3.0F, 11.0F, 1) && configValid(45.0F, 30.0F, 5), "Grenzwerte gelten");
  PRUEFE(!configValid(10.0F, 30.1F, 5) && !configValid(10.0F, 0.0F, 5), "Gasmenge nur bis 30 kg und nicht null");
  PRUEFE(!configValid(10.0F, 11.0F, 0) && !configValid(10.0F, 11.0F, 6), "Modus nur 1 bis 5");
  PRUEFE(!configValid(NAN, 11.0F, 5) && !configValid(10.0F, NAN, 5), "NAN ist ungueltig");

  // --- Nullabgleich ----------------------------------------------------------------
  PRUEFE(zeroSucceeded(0x00) && !zeroSucceeded(0x40), "Meldung 0 = Erfolg");
  PRUEFE(zeroWarnBits(0x40) == kWarnMotion && zeroWarnBits(0x20) == kWarnIncline && zeroWarnBits(0x10) == kWarnTemperature,
         "Warnbits im oberen Halbbyte");

  // --- Zustand ---------------------------------------------------------------------
  State s;
  const uint8_t keiner[6] = {0, 0, 0, 0, 0, 0};
  PRUEFE(!s.hasTarget(), "ohne Auswahl kein Ziel");
  s.setTarget(keiner);
  PRUEFE(!s.hasTarget(), "alles 0 heisst: kein Sensor");
  s.setTarget(mac);
  PRUEFE(s.hasTarget() && s.isTarget(mac) && !s.isTarget(anderer), "nur der gewaehlte Sensor zaehlt");
  auto sn = s.snapshot(1000);
  PRUEFE(!sn.seen && !sn.valid, "vor dem ersten Rundruf: nichts gesehen");
  paket(p, 0x09CC, 0x82, 0x40, 0x5A, mac);
  decode(p, 14, nullptr, false, r);
  s.feed(r, -71, 5000);
  sn = s.snapshot(5000);
  PRUEFE(sn.seen && sn.valid && sn.fresh && sn.percent == 64 && sn.rssi == -71 && sn.ageMs == 0, "64 % uebernommen");
  PRUEFE(sn.reading.batteryPct == 90 && sn.reading.usage == 2, "Batterie und Modus im Zustand");
  sn = s.snapshot(5000 + kTimeoutMs);
  PRUEFE(sn.valid, "genau 20 min alt gilt noch");
  sn = s.snapshot(5000 + kTimeoutMs + 1);
  PRUEFE(!sn.valid && !sn.fresh && sn.seen, "aelter als 20 min: keine Daten, aber schon gesehen");
  paket(p, 0x09CC, 0x85, 0xFF, 0x50, mac);
  decode(p, 14, nullptr, false, r);
  s.feed(r, -70, 6000);
  sn = s.snapshot(6000);
  PRUEFE(sn.fresh && !sn.valid && sn.reading.status == Status::NotReady, "frischer Rundruf ohne Fuellstand: nicht gueltig");
  s.setTarget(anderer);
  PRUEFE(!s.snapshot(6001).seen, "neue Wahl vergisst den alten Wert");

  // Ueberlauf von millis() (alle ~49 Tage) darf das Alter nicht stoeren.
  State u; u.setTarget(mac);
  const uint32_t knapp = 0xFFFFFFFFu - 1000u;
  paket(p, 0x09CC, 0x82, 0x40, 0x5A, mac); decode(p, 14, nullptr, false, r);
  u.feed(r, -60, knapp);
  const uint32_t spaeter = knapp + 2000u;           // laeuft ueber 0 hinweg
  PRUEFE(u.snapshot(spaeter).valid && u.snapshot(spaeter).ageMs == 2000u, "Ueberlauf: Alter stimmt");

  printf(fehler ? "FEHLER: %d\n" : "alle Pruefungen bestanden\n", fehler);
  return fehler ? 1 : 0;
}
