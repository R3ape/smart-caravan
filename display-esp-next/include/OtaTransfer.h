#pragma once
// Fensterbasierte Uebertragung des Sensor-Images ueber BLE (Display-Seite).
//
// Warum nicht mehr jedes Paket einzeln quittieren? Ein Schreibzugriff mit Antwort
// braucht pro Paket einen vollen Hin- und Rueckweg im Verbindungsintervall. Bei
// 181-Byte-Paketen und rund 6500 Paketen fuer ein Sensor-Image waren das ueber
// 15 Minuten - und jede gestoerte Antwort konnte den ganzen Lauf abbrechen.
//
// Jetzt: Pakete tragen ihren Versatz im Image und werden ohne Einzelquittung in
// Fenstern gesendet; danach wird einmal der Stand des Sensors gelesen. Fehlt etwas
// (Sendewarteschlange voll, Funkstoerung), nimmt der Sensor spaetere Pakete nicht
// an, meldet aber seinen Stand - das Display setzt genau dort wieder an. Ein
// verlorenes Paket kostet damit hoechstens ein Fenster statt den ganzen Transfer.
//
// Dieser Kern kennt weder BLE noch Dateien und ist deshalb am Rechner testbar.

#include <stdint.h>
#include <stddef.h>

namespace ota {

class Link {
 public:
  virtual ~Link() = default;
  virtual bool connected() = 0;
  // Ein Datenpaket ohne Quittung senden. false = nicht angenommen (Warteschlange
  // voll); dann wurde garantiert nichts gesendet und ein Wiederholen ist gefahrlos.
  virtual bool sendAt(uint32_t offset, const uint8_t* data, size_t length) = 0;
  // Stand des Sensors lesen. false = Lesen fehlgeschlagen.
  virtual bool readStatus(uint32_t& received, uint8_t& phase) = 0;
  // Bytes des Images ab 'offset' holen (aus der Paketdatei).
  virtual bool readImage(uint32_t offset, uint8_t* out, size_t length) = 0;
  virtual void pauseMs(uint32_t ms) = 0;
};

enum class Result : uint8_t {
  Ok,
  ConnectionLost,   // Verbindung weg
  SensorFailed,     // Sensor meldet Fehler oder unplausiblen Stand
  StatusMissing,    // Stand liess sich nicht mehr lesen
  Stalled,          // trotz Wiederholen kein Fortschritt
  FileError,        // Paketdatei nicht lesbar
  SendBlocked,      // Sendewarteschlange blieb dauerhaft voll
};

struct Config {
  size_t chunk = 176;            // Nutzdaten je Paket (ohne die 5 Byte Kopf)
  unsigned window = 12;          // Pakete je Fenster
  unsigned maxStalls = 6;        // Fenster ohne Fortschritt hintereinander
  unsigned statusTries = 4;      // Leseversuche je Fenster
  unsigned maxMissedRounds = 3;  // Fenster hintereinander ohne lesbaren Stand
  unsigned sendRetries = 100;    // Wiederholungen bei voller Warteschlange
  uint32_t sendRetryPauseMs = 5;
  uint32_t statusRetryPauseMs = 60;
};

struct Stats {
  uint32_t rounds = 0;           // gesendete Fenster
  uint32_t acked = 0;            // vom Sensor bestaetigter Stand
  uint32_t lostBytes = 0;        // Bytes, die wiederholt werden mussten
  uint32_t statusRetries = 0;
  uint32_t sendRetries = 0;
};

inline Result sendImage(Link& link, uint32_t imageSize, const Config& cfg, Stats& st,
                        void (*progress)(uint32_t, uint32_t) = nullptr) {
  uint8_t buffer[240];
  const size_t chunk = cfg.chunk > sizeof(buffer) ? sizeof(buffer) : cfg.chunk;
  if (chunk == 0 || cfg.window == 0) return Result::SensorFailed;
  uint32_t acked = st.acked;
  unsigned stalls = 0, missed = 0;
  while (acked < imageSize) {
    if (!link.connected()) return Result::ConnectionLost;
    uint32_t offset = acked;
    for (unsigned n = 0; n < cfg.window && offset < imageSize; ++n) {
      const size_t length = (imageSize - offset) < chunk ? (imageSize - offset) : chunk;
      if (!link.readImage(offset, buffer, length)) return Result::FileError;
      unsigned tries = 0;
      while (!link.sendAt(offset, buffer, length)) {
        if (!link.connected()) return Result::ConnectionLost;
        if (++tries > cfg.sendRetries) return Result::SendBlocked;
        ++st.sendRetries;
        link.pauseMs(cfg.sendRetryPauseMs);
      }
      offset += static_cast<uint32_t>(length);
    }
    ++st.rounds;
    uint32_t received = 0;
    uint8_t phase = 0;
    bool read = false;
    for (unsigned t = 0; t < cfg.statusTries && !read; ++t) {
      if (!link.connected()) return Result::ConnectionLost;
      read = link.readStatus(received, phase);
      if (!read) { ++st.statusRetries; link.pauseMs(cfg.statusRetryPauseMs); }
    }
    if (!read) {
      // Den Stand nicht lesen zu koennen heisst nicht, dass etwas verloren ging. Das
      // Fenster wird einfach noch einmal ab dem letzten bekannten Stand gesendet (der
      // Sensor verwirft Doppelte); erst wenn es mehrmals hintereinander nicht klappt,
      // ist die Verbindung ernsthaft gestoert.
      if (++missed >= cfg.maxMissedRounds) return Result::StatusMissing;
      link.pauseMs(100);
      continue;
    }
    missed = 0;
    if (phase != 2) return Result::SensorFailed;            // Fehler oder unerwarteter Zustand
    if (received < acked || received > offset) return Result::SensorFailed;  // unplausibel
    if (received < offset) st.lostBytes += offset - received;
    if (received == acked) {
      if (++stalls > cfg.maxStalls) return Result::Stalled;
      link.pauseMs(40u * stalls);                            // Funk kurz in Ruhe lassen
    } else {
      stalls = 0;
    }
    acked = received;
    st.acked = acked;
    if (progress) progress(acked, imageSize);
  }
  return Result::Ok;
}

}  // namespace ota
