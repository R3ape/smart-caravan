#pragma once

#include <Arduino.h>

// Optional: include/Secrets.example.h nach include/Secrets.h kopieren. Dort
// liegen Adresse und Schluessel des Victron-Reglers. Ohne die Datei gelten die
// leeren Vorgaben weiter unten; beides laesst sich auch am Display einstellen.
#if __has_include("Secrets.h")
#include "Secrets.h"
#endif

#ifndef VICTRON_BLE_ADDRESS
#define VICTRON_BLE_ADDRESS ""
#endif
#ifndef VICTRON_BLE_KEY
#define VICTRON_BLE_KEY ""
#endif

namespace config {
constexpr uint32_t SERIAL_BAUD = 115200;

namespace pins {
constexpr uint8_t I2C_SDA = 21;
constexpr uint8_t I2C_SCL = 22;
constexpr uint8_t WATER_RX = 16;   // A02YYUW TX -> ESP RX
constexpr uint8_t WATER_TX = 17;   // optional: A02YYUW RX / mode selection
constexpr uint8_t ONEWIRE = 27;
constexpr uint8_t VEDIRECT_RX = 26;
// Gaswaage (HX711 Waegezelle). DOUT ist Dateneingang -> GPIO34 (input-only, ideal).
// SCK ist Taktausgang -> GPIO32 (ausgangsfaehig, kein Strapping-Pin).
constexpr uint8_t HX711_DOUT = 34;  // HX711 DT  (Datenausgang HX711 -> ESP-Eingang)
constexpr uint8_t HX711_SCK = 32;   // HX711 SCK (PD_SCK, Takt ESP -> HX711)
}  // namespace pins

namespace bms {
constexpr bool ENABLED = true;
// Ziel-MAC des JBD-BMS (Typ BOH-KT-176/DP04S007). Leer = Kopplung nur manuell
// (empfohlen); die gewaehlte Adresse wird persistent im NVS ("bmsAddr") abgelegt
// und ueberschreibt diesen Default. Keine geraetespezifische MAC im Quellcode
// hinterlegen (Datenschutz) -> ggf. in eine ungetrackte Secrets.h auslagern.
constexpr char ADDRESS[] = "";
constexpr uint32_t POLL_MS = 3000;
constexpr uint32_t OFFLINE_MS = 15000;
}  // namespace bms

namespace solar {
constexpr bool ENABLED = true;
constexpr bool BLE_ENABLED = true;
constexpr uint32_t BAUD = 19200;
constexpr uint32_t OFFLINE_MS = 15000;
// Victron per BLE wird nur in kurzen Fenstern gehoert (alle ~18 s). 15 s waren kuerzer als der Abstand
// der Fenster; schon ein verpasstes Fenster machte das Geraet "offline".
constexpr uint32_t BLE_OFFLINE_MS = 180000;   // 3 Minuten ohne gueltigen Datensatz
}  // namespace solar

namespace water {
constexpr bool ENABLED = true;
constexpr uint32_t BAUD = 9600;
constexpr uint16_t FULL_DISTANCE_MM = 82;
constexpr uint16_t EMPTY_DISTANCE_MM = 630;
constexpr float CAPACITY_LITERS = 120.0F;
constexpr uint16_t MIN_VALID_MM = 30;   // Beginn der Totzone des A02YYUW; darunter ist der Wert nicht verwertbar
constexpr uint16_t MAX_VALID_MM = 3000;
}  // namespace water

namespace level {
constexpr bool ENABLED = true;
constexpr uint8_t BNO055_ADDRESS = 0x28;
constexpr uint32_t SAMPLE_MS = 200;
// Used later by the display/UI to estimate support-block heights.
constexpr float VEHICLE_LENGTH_MM = 7600.0F;
constexpr float VEHICLE_WIDTH_MM = 2300.0F;
}  // namespace level

namespace gas {
// Gasflaschen-Waage per HX711 (Pins in config::pins::HX711_DOUT / HX711_SCK).
//
// Ein- und ausgeschaltet wird sie ueber die Modulmaske am Display (MOD_GAS),
// nicht mehr hier: sonst muesste man zum Nachruesten den Quelltext aendern und
// neu bauen. Alle Werte unten sind nur noch ANFANGSWERTE fuer den Erstbetrieb;
// im laufenden Betrieb gelten die am Display eingestellten und im NVS
// gespeicherten Groessen (gasOff, gasScale, gasTare, gasCap).
constexpr uint32_t SAMPLE_MS = 2000;
constexpr long CAL_OFFSET = 0;         // Rohwert bei unbelasteter Zelle (Tara)
// Rohwerte je Kilogramm. 1.0 gilt ausdruecklich als "noch nicht kalibriert" -
// solange bleibt die Gasanzeige leer. Kalibriert wird am Display: leere Waage
// tarieren, bekanntes Gewicht auflegen, dessen kg eintragen.
constexpr float CAL_SCALE = 1.0F;
constexpr float BOTTLE_TARE_KG = 14.0F;  // Leergewicht der Flasche (Stahl, ohne Gas)
constexpr float GAS_FULL_KG = 11.0F;     // Fuellgewicht Gas bei voll
}  // namespace gas

namespace climate {
constexpr bool BME280_ENABLED = true;
constexpr uint8_t BME280_I2C_ADDRESS = 0x76; // 0x77 on some breakouts
constexpr uint32_t BME280_SAMPLE_MS = 3000;
constexpr bool DS18B20_ENABLED = true;
constexpr uint32_t DS18B20_SAMPLE_MS = 5000;
// ANFANGSWERTE, falls im NVS nichts steht. Zugeordnet wird am Display
// (Einstellungen -> Sensoren -> Temperaturfuehler zuordnen), gespeichert unter
// "dsOut"/"dsAwn". Leer heisst: keine Zuordnung, dann greift ersatzweise die
// Busreihenfolge - die kann beim Wiederanlauf aber vertauschen.
constexpr char OUTSIDE_ROM[] = "";
constexpr char AWNING_ROM[] = "";
}  // namespace climate
}  // namespace config
