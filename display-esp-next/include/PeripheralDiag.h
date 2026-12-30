#pragma once

#include <stdint.h>
#include "BleLink.h"

// Klartext zum Ursachencode, den der Sensor-ESP fuer BMS und Victron meldet.
// Rueckgabe: deutscher Schluessel fuer tr() oder nullptr, wenn es keinen Grund gibt
// (Code 0, auch bei einem aelteren Sensor ohne Codes).
inline const char* peripheralDiagText(uint8_t role, uint8_t code) {
  if (code == 0) return nullptr;
  if (role == BLE_DEV_BMS) {
    switch (code) {
      case BMS_DIAG_NOT_SEEN:       return "Der Sensor h\xC3\xB6rt das BMS nicht. Zu weit weg, oder es ist schon mit einem Handy verbunden.";
      case BMS_DIAG_CONNECT_FAILED: return "Die Verbindung zum BMS kommt nicht zustande. Ist die BMS-App am Handy noch offen?";
      case BMS_DIAG_NO_SERVICE:     return "Das BMS hat nicht die erwartete JBD-Schnittstelle.";
      case BMS_DIAG_NO_ANSWER:      return "Verbunden, aber das BMS antwortet nicht auf die Abfrage.";
      case BMS_DIAG_BAD_FRAME:      return "Das BMS antwortet mit ung\xC3\xBCltigen Daten.";
      case BMS_DIAG_DISCONNECTED:   return "Die Verbindung zum BMS wurde getrennt.";
      case BMS_DIAG_WRITE_REFUSED:  return "Das BMS lehnt die Abfrage ab. Vermutlich ist ein Passwort oder eine Kopplung n\xC3\xB6tig.";
      case BMS_DIAG_OTHER_DATA:     return "Das BMS sendet Daten, aber nicht im JBD-Format.";
      case BMS_DIAG_PASSWORD_WRONG: return "Das BMS hat die Anmeldung abgelehnt. Vermutlich ist ein eigenes Passwort gesetzt.";
      default: return nullptr;
    }
  }
  if (role == BLE_DEV_VICTRON) {
    switch (code) {
      case SOLAR_DIAG_KEY_MISSING:    return "Der Schl\xC3\xBCssel fehlt.";
      case SOLAR_DIAG_KEY_INVALID:    return "Der Schl\xC3\xBCssel ist ung\xC3\xBCltig: 32 Zeichen, nur 0 bis 9 und a bis f.";
      case SOLAR_DIAG_KEY_MISMATCH:   return "Der Schl\xC3\xBCssel passt nicht zu diesem Ger\xC3\xA4t.";
      case SOLAR_DIAG_DECRYPT_FAILED: return "Die Daten lassen sich nicht entschl\xC3\xBC" "sseln.";
      case SOLAR_DIAG_NO_VALUES:      return "Das Ger\xC3\xA4t meldet gerade keine Werte.";
      case SOLAR_DIAG_NOT_SEEN:       return "Der Sensor h\xC3\xB6rt dieses Ger\xC3\xA4t nicht.";
      case SOLAR_DIAG_UNSUPPORTED:    return "Das Ger\xC3\xA4t sendet, aber kein Solarregler-Datensatz.";
      case SOLAR_DIAG_TIMEOUT:        return "Das Ger\xC3\xA4t ist seit \xC3\xBC" "ber einer Minute nicht mehr zu h\xC3\xB6ren.";
      default: return nullptr;
    }
  }
  return nullptr;
}
