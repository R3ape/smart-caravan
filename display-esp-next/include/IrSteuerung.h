#pragma once
// IR-Steuerung der Klimaanlage an GPIO 6 (Stecker J8). Es gibt nur diesen einen freien Pin:
// entweder Empfaenger (Anlernen) oder Sender (Senden). Nur aus dem loop()-Task benutzen.
#include <Arduino.h>
#include "IrLogik.h"
#include "Telemetry.h"

namespace ir {

constexpr int kPin = 6;
constexpr int kVorgaben = 7, kEigene = 8, kAnzahl = kVorgaben + kEigene;
constexpr int kAus = 0;            // Befehl "Aus": immer erlaubt, loest die Sperre aus

enum class Modus : uint8_t { Aus, Anlernen, Senden };
enum class Lernen : uint8_t { Ruhe, Erste, Zweite, Gespeichert, Abweichung, Zeit, Fehler };
enum class Senden : uint8_t { Ok, NichtBereit, Gesperrt, Leer, Fehler };

void begin();
void tick(const Telemetry& t);

bool genutzt();                    // Klimaanlage per IR vorhanden (Wahl im Assistenten)
void setzeGenutzt(bool an);
Modus modus();
void setzeModus(Modus m);          // die Rueckfrage zum Umstecken stellt die Oberflaeche

bool belegt(int slot);             // Befehl angelernt
bool vorhanden(int slot);          // Vorgabe oder angelegter eigener Befehl
String name(int slot);             // Vorgaben deutsch (Schluessel fuer tr())
int anzahlBelegt();
int neuerBefehl(const char* name); // eigener Befehl; -1 = voll oder Name leer
void loesche(int slot);            // Signal loeschen, eigene Befehle auch den Namen

void lernStart(int slot);
void lernAbbruch();
Lernen lernStand();

Senden sende(int slot);
uint32_t sperreRestMs();
int zuletzt();                     // -1 = noch nichts gesendet
uint32_t zuletztEpoch();
irlogik::Reaktion reaktion();

int bedarfW();                     // Leistungsbedarf der Anlage (Warnung vor dem Einschalten)
int reaktionW();                   // Anstieg, ab dem "vermutlich gestartet" angezeigt wird
int traegerKHz();                  // wird beim Anlernen mitgespeichert
void setzeBedarfW(int w);
void setzeReaktionW(int w);
void setzeTraegerKHz(int khz);

uint32_t version();                // zaehlt bei jeder Aenderung (Oberflaeche neu zeichnen)
void loeschen();                   // Werkseinstellungen

}  // namespace ir
