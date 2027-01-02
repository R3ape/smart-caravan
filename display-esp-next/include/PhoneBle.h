#pragma once
// BLE-Zugang fuer die Handy-App (Protokoll in docs/HANDY-PROTOKOLL.md).
// Das Display bietet einen GATT-Dienst an. Die App schickt dieselben Anfragen wie die
// Weboberflaeche (GET /api/telemetry, PUT /api/config/brightness, ...); das Display reicht
// sie an den eigenen Webserver weiter und schickt die Antwort zurueck. So gibt es nur einen
// Satz Funktionen fuer WLAN und Bluetooth.
#include <Arduino.h>
#include <WebServer.h>

namespace phoneble {

// Nach NimBLEDevice::init() aufrufen (SensorLink::begin).
void begin();
// Aus loop(): arbeitet eine angekommene Anfrage ab. Kurz, wenn nichts anliegt.
void pump();

// Aus loop(): aktuellen Stand der Warnliste melden. Angemeldete Handys, die das Merkmal
// abonniert haben, werden nur bei einer Aenderung benachrichtigt.
void warnStand(uint32_t listId, uint32_t signatur, uint8_t hoechsteStufe);

// Fuer die Zugriffspruefung des Webservers (nur Anfragen von 127.0.0.1 mit dem Laufzeitschluessel
// zaehlen als "vom Handy durchgereicht"). Die Header X-Phone und X-Phone-Auth muss der Server mitschneiden.
bool isInternal(WebServer& srv);          // kommt die Anfrage aus dem BLE-Tunnel?
bool isInternalAuthed(WebServer& srv);    // ... von einem angemeldeten Handy?

// Bedienung am Display
void openPairing();                        // Kopplungsfenster 2 Minuten, neuer Code
void closePairing();
bool pairingOpen();
uint32_t pairingCode();
uint32_t pairingSecondsLeft();
int phoneCount();                          // gekoppelte Handys
void forgetAll();                          // alle Schluessel loeschen, Verbindungen trennen
int connectedCount();                      // gerade verbundene Handys
bool visible();                            // sendet das Display gerade (findbar)?

}  // namespace phoneble
