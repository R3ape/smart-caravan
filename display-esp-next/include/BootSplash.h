#pragma once

// Startbildschirm: zeigt das Logo, waehrend im Hintergrund WLAN, BLE und SD
// hochlaufen, mit einer Statuszeile darunter.
//
// Das Bild liegt NICHT im Programmspeicher, sondern als rohes RGB565 in der
// LittleFS-Partition: /bootlogo.rgb565 (1024x600) fuer Querformat und
// /bootlogo_h.rgb565 (600x1024, Zeichnung oben, Schriftzug darunter) fuer
// Hochkant, je 1.228.800 Byte. Grund: im App-Bereich sind nur rund 950 KB frei,
// die LittleFS-Partition hat 9,6 MB und lag bisher ungenutzt. Erzeugt werden die
// Dateien mit tools/make_bootlogo.py, aufs Geraet kommen sie mit
// "pio run -e waveshare_7 -t uploadfs". Welche Datei gilt, entscheidet die beim
// Start aktive Ausrichtung.
//
// Fehlt die Datei, laeuft alles normal weiter - dann erscheint statt des Logos
// nur der Schriftzug mit der Statuszeile. Der Start haengt nie am Bild.

// Ueberlagerung aufbauen und sofort zeichnen. Nach ui.begin() aufrufen.
void bootSplashShow();

// Statuszeile setzen und LVGL bedienen, damit man den Fortschritt sieht.
// Ohne sichtbaren Startbildschirm passiert nichts.
void bootSplashStatus(const char* text);

// Am Ende von setup(): bis zur Mindestanzeigedauer weiterzeichnen, dann die
// Ueberlagerung entfernen und den Bildspeicher freigeben.
void bootSplashFinish();
