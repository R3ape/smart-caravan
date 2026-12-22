#pragma once

// Taupunkt, absolute Feuchte und Kondensationsgefahr.
//
// Bewusst frei von Arduino: so laesst sich die Physik im Hosttest pruefen,
// statt sie zu behaupten. Alle Temperaturen in Grad Celsius, Feuchte in
// Prozent, absolute Feuchte in Gramm je Kubikmeter.

#include <math.h>

namespace feuchte {

// Magnus-Formel, gueltig von -45 bis +60 Grad. Saettigungsdampfdruck in hPa.
inline float saettigungsdruckHPa(float tC) {
  return 6.112F * expf(17.62F * tC / (243.12F + tC));
}

// Taupunkt: die Temperatur, bei der die vorhandene Feuchte gerade kondensiert.
inline float taupunktC(float tC, float rhProzent) {
  if (!(rhProzent > 0.0F) || !isfinite(tC)) return NAN;
  if (rhProzent > 100.0F) rhProzent = 100.0F;
  const float alpha = logf(rhProzent / 100.0F) + 17.62F * tC / (243.12F + tC);
  return 243.12F * alpha / (17.62F - alpha);
}

// Absolute Feuchte in g/m3 - das ist die Groesse, die beim Lueften
// tatsaechlich ausgetauscht wird. Die relative Feuchte allein sagt darueber
// nichts: 80 % bei 5 Grad sind WENIGER Wasser als 50 % bei 20 Grad.
inline float absoluteFeuchteGm3(float tC, float rhProzent) {
  if (!isfinite(tC) || !isfinite(rhProzent)) return NAN;
  const float e = rhProzent / 100.0F * saettigungsdruckHPa(tC);
  return 216.7F * e / (tC + 273.15F);
}

// Wieviel Wasser die Aussenluft HOECHSTENS tragen kann (also bei 100 %).
// Ohne Aussen-Feuchtefuehler ist das die einzige belastbare Schranke - und
// sie genuegt: liegt schon dieser Hoechstwert unter der Innenfeuchte, dann
// trocknet Lueften den Innenraum SICHER, unabhaengig vom Wetter draussen.
inline float aussenFeuchteHoechstensGm3(float tAussenC) {
  return absoluteFeuchteGm3(tAussenC, 100.0F);
}

// Anteil, um den die kaelteste Innenflaeche der Aussentemperatur naeherliegt
// als der Raumluft. 0 = so kalt wie draussen, 1 = so warm wie drinnen.
// 0,3 unterstellt ein schlecht gedaemmtes Fenster - im Wohnwagen die Stelle,
// an der sich Kondenswasser zuerst zeigt. Wandflaechen liegen guenstiger,
// Metallrahmen ungünstiger; der Wert ist die Stellschraube, falls die Warnung
// zu oft oder zu selten kommt.
constexpr float kFlaechenfaktor = 0.30F;

inline float kaelteFlaecheC(float tInnenC, float tAussenC) {
  if (!isfinite(tInnenC) || !isfinite(tAussenC)) return NAN;
  return tAussenC + kFlaechenfaktor * (tInnenC - tAussenC);
}

enum class Stufe : uint8_t {
  Unbekannt = 0,   // Feuchte fehlt (BMP280) oder Aussenwert fehlt
  Ok        = 1,
  Warnung   = 2,   // Reserve wird knapp
  Akut      = 3,   // Taupunkt erreicht die kalte Flaeche: es schlaegt sich nieder
};

struct Lage {
  Stufe stufe = Stufe::Unbekannt;
  float taupunkt = NAN;
  float reserveK = NAN;        // Abstand kalte Flaeche zum Taupunkt, in Kelvin
  float innenGm3 = NAN;
  float aussenHoechstensGm3 = NAN;
  bool  lueftenHilft = false;  // sicher trockener, auch bei Nebel draussen
};

// Ab hier wird gewarnt: unter 2 K Reserve ist Kondensat eine Frage von Stunden.
constexpr float kWarnschwelleK = 2.0F;

inline Lage bewerten(float tInnenC, float rhProzent, float tAussenC) {
  Lage l;
  if (!isfinite(tInnenC) || !isfinite(rhProzent) || !isfinite(tAussenC)) return l;
  l.taupunkt = taupunktC(tInnenC, rhProzent);
  l.innenGm3 = absoluteFeuchteGm3(tInnenC, rhProzent);
  l.aussenHoechstensGm3 = aussenFeuchteHoechstensGm3(tAussenC);
  l.lueftenHilft = l.aussenHoechstensGm3 < l.innenGm3;
  const float flaeche = kaelteFlaecheC(tInnenC, tAussenC);
  l.reserveK = flaeche - l.taupunkt;
  l.stufe = l.reserveK <= 0.0F           ? Stufe::Akut
            : l.reserveK <= kWarnschwelleK ? Stufe::Warnung
                                           : Stufe::Ok;
  return l;
}

}  // namespace feuchte
