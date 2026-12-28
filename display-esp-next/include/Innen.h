#pragma once
// Innen 1 aus zwei moeglichen Quellen: dem Klimasensor der Sensor-Box und einem
// BME280/BMP280 am I2C-Anschluss des Displays. Reine Rechenlogik ohne Hardware,
// damit sie am Rechner testbar ist (tests/host/test_innen.cpp).
//
// Grundregel: Luftfeuchte gehoert immer zur Temperatur DES Sensors, der sie
// gemessen hat. Der Taupunkt wird deshalb nie aus der Feuchte des einen und der
// Temperatur des anderen Sensors gerechnet; "feuchteTempC" nennt die passende
// Temperatur dazu.
#include <cmath>
#include <cstdint>

namespace innen {

enum Modus : uint8_t {
  SensorBox  = 0,   // nur der Sensor der Sensor-Box (Display-Sensor ist aus)
  Mittelwert = 1,   // Mittelwert beider, sonst der, der gerade Werte liefert
  NurDisplay = 2,   // nur der Sensor am Display
  ModusAnzahl
};

struct Quelle {
  bool gueltig = false;       // Sensor liefert aktuell brauchbare Werte
  float tempC = NAN;
  float feuchte = NAN;        // NAN beim BMP280 (kein Feuchtefuehler)
  float druckHPa = NAN;
};

struct Ergebnis {
  float tempC = NAN;
  float feuchte = NAN;
  float feuchteTempC = NAN;   // Temperatur des Sensors, der die Feuchte gemessen hat
  float druckHPa = NAN;
};

inline bool tempOk(const Quelle& q) {
  return q.gueltig && std::isfinite(q.tempC) && q.tempC > -50.0F && q.tempC < 80.0F;
}
inline bool feuchteOk(const Quelle& q) {
  return tempOk(q) && std::isfinite(q.feuchte) && q.feuchte >= 0.0F && q.feuchte <= 100.0F;
}
inline bool druckOk(const Quelle& q) {
  return q.gueltig && std::isfinite(q.druckHPa) && q.druckHPa > 300.0F && q.druckHPa < 1100.0F;
}

inline Ergebnis mischen(uint8_t modus, const Quelle& box, const Quelle& disp) {
  Ergebnis e;
  if (modus >= ModusAnzahl) modus = SensorBox;
  const bool useBox  = modus != NurDisplay;
  const bool useDisp = modus != SensorBox;
  const bool tb = useBox && tempOk(box);
  const bool td = useDisp && tempOk(disp);

  // Temperatur: explizit gewaehlte Quelle nie stillschweigend ersetzen (ein Ausfall
  // soll sichtbar sein). Nur der Mittelwert faellt auf den noch arbeitenden zurueck.
  if (tb && td)      e.tempC = (box.tempC + disp.tempC) / 2.0F;
  else if (tb)       e.tempC = box.tempC;
  else if (td)       e.tempC = disp.tempC;

  // Feuchte: vom bevorzugten Sensor, hat der keine (BMP280) oder ist er ausgefallen,
  // vom anderen. Im Modus "nur Sensor-Box" bleibt der Display-Sensor ganz aussen vor.
  const Quelle* feuchteQ = nullptr;
  if (modus == NurDisplay) {
    if (feuchteOk(disp)) feuchteQ = &disp;
    else if (feuchteOk(box)) feuchteQ = &box;
  } else {
    if (feuchteOk(box)) feuchteQ = &box;
    else if (useDisp && feuchteOk(disp)) feuchteQ = &disp;
  }
  if (feuchteQ) { e.feuchte = feuchteQ->feuchte; e.feuchteTempC = feuchteQ->tempC; }

  // Druck aendert sich im Raum nicht merklich: erste brauchbare Quelle.
  const Quelle* erste  = (modus == NurDisplay) ? &disp : &box;
  const Quelle* zweite = (modus == NurDisplay) ? &box : &disp;
  if (druckOk(*erste)) e.druckHPa = erste->druckHPa;
  else if (modus != SensorBox && druckOk(*zweite)) e.druckHPa = zweite->druckHPa;
  return e;
}

}  // namespace innen
