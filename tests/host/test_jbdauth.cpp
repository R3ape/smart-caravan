// Prueft die Anmeldung am JBD-BMS: Rahmenaufbau, Summe und Verschluesselung gegen von Hand gerechnete Werte
// (Ablauf wie in der offenen Bibliothek syssi/esphome-jbd-bms), dazu das Lesen von Antworten und der MAC.
#include <cstdio>
#include <cstring>
#include "JbdAuth.h"

static int fehler = 0;
static void pruefe(bool ok, const char* was) { if (!ok) { ++fehler; printf("  FEHLER: %s\n", was); } }
static bool gleich(const uint8_t* a, const uint8_t* b, size_t n) { return memcmp(a, b, n) == 0; }

int main() {
  uint8_t f[jbdauth::MAX_FRAME];

  // App-Schluessel: FF AA 15 06 "000000" Summe = 0x15+0x06+6*0x30 = 0x13B -> 0x3B
  size_t n = jbdauth::appKey(f);
  static const uint8_t erwartetKey[] = {0xFF, 0xAA, 0x15, 0x06, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x3B};
  pruefe(n == sizeof(erwartetKey) && gleich(f, erwartetKey, n), "App-Schluessel-Rahmen");

  // Zufallszahl anfordern: FF AA 17 00 17
  n = jbdauth::randomRequest(f);
  static const uint8_t erwartetRnd[] = {0xFF, 0xAA, 0x17, 0x00, 0x17};
  pruefe(n == sizeof(erwartetRnd) && gleich(f, erwartetRnd, n), "Zufallszahl-Anforderung");

  // Passwort 123123, MAC a1:b2:c3:d4:e5:f6, Zufallszahl 0x10: Byte i = (mac[i] ^ pw[i]) + 0x10
  uint8_t mac[6];
  pruefe(jbdauth::parseMac("a1:b2:c3:d4:e5:f6", mac), "MAC lesen");
  static const uint8_t macSoll[6] = {0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6};
  pruefe(gleich(mac, macSoll, 6), "MAC in gedruckter Reihenfolge");
  pruefe(jbdauth::parseMac("A1:B2:C3:D4:E5:F6", mac) && gleich(mac, macSoll, 6), "MAC in Grossbuchstaben");
  pruefe(!jbdauth::parseMac("a1:b2:c3:d4:e5", mac), "zu kurze MAC abgelehnt");
  pruefe(!jbdauth::parseMac("a1-b2-c3-d4-e5-f6", mac), "MAC mit falschem Trenner abgelehnt");
  pruefe(!jbdauth::parseMac("zz:b2:c3:d4:e5:f6", mac), "MAC mit Nichthex abgelehnt");
  jbdauth::parseMac("a1:b2:c3:d4:e5:f6", mac);
  n = jbdauth::userPassword(mac, "123123", 0x10, f);
  uint8_t soll[11] = {0xFF, 0xAA, 0x18, 0x06};
  const char* pw = "123123";
  for (int i = 0; i < 6; ++i) soll[4 + i] = static_cast<uint8_t>((macSoll[i] ^ pw[i]) + 0x10);
  soll[10] = static_cast<uint8_t>(0x18 + 0x06 + soll[4] + soll[5] + soll[6] + soll[7] + soll[8] + soll[9]);
  pruefe(n == 11 && gleich(f, soll, 11), "Passwort-Rahmen");
  pruefe(f[4] == 0xA0, "erstes Passwortbyte: (0xA1 ^ 0x31) + 0x10 = 0xA0");

  // Anmeldewort: ueber die MAC hinaus mit 0 verknuepft, Zufallszahl 0x00 -> Klartext nach den ersten 6 Bytes
  n = jbdauth::rootPassword(mac, 0x00, f);
  pruefe(n == 20 && f[2] == 0x1D && f[3] == 15, "Anmeldewort-Rahmen: Befehl und Laenge");
  pruefe(f[4 + 6] == 'w', "Byte 7 ohne MAC = 'w' (Anmeldewort JBDbtpwd!@#2023, Zufallszahl 0)");
  pruefe(f[4 + 8] == '!', "Byte 9 = '!'");
  pruefe(f[4 + 0] == static_cast<uint8_t>(0xA1 ^ 'J'), "Byte 1 ist mit der MAC verknuepft");
  pruefe(f[4 + 14] == '3', "letztes Byte = '3'");

  // Antworten lesen
  jbdauth::Reply r;
  static const uint8_t okAntwort[] = {0xFF, 0xAA, 0x15, 0x01, 0x02, 0x18};   // 0x15+1+2 = 0x18
  pruefe(jbdauth::parse(okAntwort, sizeof(okAntwort), r) && r.command == 0x15 && r.length == 1 && r.data[0] == 0x02, "Antwort kein Passwort noetig");
  static const uint8_t schlecht[] = {0xFF, 0xAA, 0x15, 0x01, 0x02, 0x19};
  pruefe(!jbdauth::parse(schlecht, sizeof(schlecht), r), "falsche Summe abgelehnt");
  static const uint8_t kurz[] = {0xFF, 0xAA, 0x15};
  pruefe(!jbdauth::parse(kurz, sizeof(kurz), r), "zu kurze Antwort abgelehnt");
  static const uint8_t normal[] = {0xDD, 0x03, 0x00, 0x00, 0xFF, 0xFD, 0x77};
  pruefe(!jbdauth::parse(normal, sizeof(normal), r), "normaler JBD-Rahmen ist keine Anmeldeantwort");
  static const uint8_t ohneDaten[] = {0xFF, 0xAA, 0x17, 0x00, 0x17};
  pruefe(jbdauth::parse(ohneDaten, sizeof(ohneDaten), r) && r.length == 0, "Antwort ohne Daten");

  // Passwoerter
  pruefe(jbdauth::validPassword("123123"), "Standardpasswort gueltig");
  pruefe(jbdauth::validPassword("aB3$x9"), "Passwort mit Sonderzeichen");
  pruefe(!jbdauth::validPassword("12345"), "zu kurz");
  pruefe(!jbdauth::validPassword("1234567"), "zu lang");
  pruefe(!jbdauth::validPassword("12 123"), "Leerzeichen nicht erlaubt");
  pruefe(!jbdauth::validPassword(nullptr), "kein Passwort");

  if (fehler) { printf("%d Fehler\n", fehler); return 1; }
  printf("alle Pruefungen bestanden\n");
  return 0;
}
