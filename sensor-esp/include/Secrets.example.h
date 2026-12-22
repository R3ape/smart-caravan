#pragma once

// Diese Datei nach include/Secrets.h kopieren und ausfuellen. Secrets.h ist
// nicht versioniert. Alles hier ist OPTIONAL - dieselben Werte lassen sich am
// Display einstellen und werden dann im NVS des Sensors gespeichert.

// VictronConnect > Produktinfo > Instant readout details > Encryption data.
// Der Schluessel hat 32 Hexadezimalzeichen. Die Adresse darf leer bleiben, dann
// wird der erste Rundruf angenommen, der zu diesem Schluessel passt.
#define VICTRON_BLE_ADDRESS ""
#define VICTRON_BLE_KEY ""
