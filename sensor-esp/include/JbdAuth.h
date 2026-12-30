#pragma once
// Anmeldung am JBD-BMS (Hersteller DGJBD, neuere Firmware). Ein solches BMS ignoriert alle Abfragen stumm, bis sich
// der Sensor wie die JBD-App angemeldet hat. Ablauf (so beschreibt ihn die offene Bibliothek syssi/esphome-jbd-bms):
//   1. App-Schluessel "000000" senden      -> Antwort 0x02: kein Passwort noetig, Zugriff frei
//                                             Antwort 0x00: Passwort noetig
//                                             Antwort 0x01: Schluessel abgelehnt
//   2. Zufallszahl anfordern               -> Antwort: ein Byte
//   3. Passwort (6 Zeichen, Werk: 123123) mit MAC und Zufallszahl verschluesselt senden -> Antwort 0x00 = angenommen
//   4. neue Zufallszahl anfordern, dann das feste Anmeldewort der JBD-App, ebenso verschluesselt -> Antwort 0x00 = frei
// Rahmen: FF AA <Befehl> <Laenge> <Daten...> <Summe>; die Summe ist die Summe von Befehl, Laenge und Daten (mod 256).
// Der Sensor fragt danach nur ab; es werden weiterhin keine Einstellungen am BMS geschrieben.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace jbdauth {

constexpr uint8_t CMD_APP_KEY = 0x15;
constexpr uint8_t CMD_RANDOM  = 0x17;
constexpr uint8_t CMD_USER_PW = 0x18;
constexpr uint8_t CMD_ROOT_PW = 0x1D;
constexpr size_t  MAX_FRAME   = 24;
constexpr size_t  PASSWORD_LEN = 6;

inline uint8_t checksum(const uint8_t* bytes, size_t length) {
  uint8_t sum = 0;
  for (size_t i = 0; i < length; ++i) sum = static_cast<uint8_t>(sum + bytes[i]);
  return sum;
}

inline size_t build(uint8_t command, const uint8_t* data, uint8_t length, uint8_t* out) {
  out[0] = 0xFF; out[1] = 0xAA; out[2] = command; out[3] = length;
  if (length) memcpy(out + 4, data, length);
  out[4 + length] = checksum(out + 2, 2u + length);
  return 5u + length;
}

inline size_t appKey(uint8_t* out) {
  static const uint8_t key[6] = {'0', '0', '0', '0', '0', '0'};
  return build(CMD_APP_KEY, key, sizeof(key), out);
}

inline size_t randomRequest(uint8_t* out) { return build(CMD_RANDOM, nullptr, 0, out); }

// mac = Adresse in der gedruckten Reihenfolge (a1:b2:... -> mac[0] = 0xa1); password = genau 6 Zeichen.
inline size_t userPassword(const uint8_t mac[6], const char* password, uint8_t random, uint8_t* out) {
  uint8_t data[PASSWORD_LEN];
  for (size_t i = 0; i < PASSWORD_LEN; ++i)
    data[i] = static_cast<uint8_t>((mac[i] ^ static_cast<uint8_t>(password[i])) + random);
  return build(CMD_USER_PW, data, sizeof(data), out);
}

// Festes Anmeldewort der JBD-App (keine Nutzergeheimnis, steht in der offenen Bibliothek).
inline size_t rootPassword(const uint8_t mac[6], uint8_t random, uint8_t* out) {
  static const char word[] = "JBDbtpwd!@#2023";   // 15 Zeichen
  uint8_t data[15];
  for (size_t i = 0; i < sizeof(data); ++i) {
    const uint8_t m = i < 6 ? mac[i] : 0;
    data[i] = static_cast<uint8_t>((m ^ static_cast<uint8_t>(word[i])) + random);
  }
  return build(CMD_ROOT_PW, data, sizeof(data), out);
}

struct Reply { uint8_t command = 0; uint8_t length = 0; uint8_t data[16] = {}; };

// Gueltige Antwort des BMS? (Kennung FF AA, Laenge und Summe stimmen)
inline bool parse(const uint8_t* bytes, size_t length, Reply& reply) {
  if (length < 5 || bytes[0] != 0xFF || bytes[1] != 0xAA) return false;
  const uint8_t n = bytes[3];
  if (n > sizeof(reply.data) || length < 5u + n) return false;
  if (checksum(bytes + 2, 2u + n) != bytes[4 + n]) return false;
  reply.command = bytes[2]; reply.length = n;
  if (n) memcpy(reply.data, bytes + 4, n);
  return true;
}

// "a1:b2:c3:d4:e5:f6" (Gross- oder Kleinschreibung) -> 6 Byte in gedruckter Reihenfolge
inline bool parseMac(const char* text, uint8_t mac[6]) {
  if (!text) return false;
  for (int i = 0; i < 6; ++i) {
    int v = 0;
    for (int k = 0; k < 2; ++k) {
      const char c = *text++;
      int d;
      if (c >= '0' && c <= '9') d = c - '0';
      else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
      else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
      else return false;
      v = v * 16 + d;
    }
    mac[i] = static_cast<uint8_t>(v);
    if (i < 5) { if (*text++ != ':') return false; }
  }
  return *text == '\0';
}

// Ein Passwort ist genau 6 sichtbare Zeichen.
inline bool validPassword(const char* text) {
  if (!text || strlen(text) != PASSWORD_LEN) return false;
  for (size_t i = 0; i < PASSWORD_LEN; ++i) if (text[i] < 0x21 || text[i] > 0x7E) return false;
  return true;
}

}  // namespace jbdauth
