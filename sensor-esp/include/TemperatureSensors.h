#pragma once

#include <DallasTemperature.h>
#include <OneWire.h>
#include "Ds18Slots.h"
#include "Types.h"

class TemperatureSensors {
 public:
  TemperatureSensors();
  void begin();
  void tick();
  const ClimateData& climate() const { return climate_; }
  String discoveredRoms() const;
  uint8_t deviceCount() const { return detectedCount_; }

  // --- Zuordnung Aussen/Vorzelt ueber die ROM-Adresse -----------------------
  // Sie haengt bewusst NICHT an der Busreihenfolge: die kann sich beim
  // Wiederanlauf aendern und wuerde die Fuehler vertauschen. Eine Adresse aus
  // lauter Nullen bedeutet "nicht zugeordnet" - dann greift ersatzweise die
  // Busreihenfolge, damit ueberhaupt etwas angezeigt wird.
  void setAssignment(const uint8_t outside[8], const uint8_t awning[8]);
  const uint8_t* assignedOutside() const { return assignedOutside_; }
  const uint8_t* assignedAwning() const { return assignedAwning_; }
  bool isAssigned() const;

  // Fuer die Auswahlliste am Display: gefundene Adresse und ihr aktueller Wert.
  // Ueber den Messwert laesst sich ein Fuehler durch Anfassen erkennen.
  const uint8_t* romAt(uint8_t index) const;
  float tempAt(uint8_t index);

  // Waehrend der Zuordnung am Display schneller messen. Im Dauerbetrieb sind
  // 5 s richtig - beim Zuordnen nimmt der Nutzer einen Fuehler in die Hand und
  // wartet darauf, dass DER Wert steigt; bis zu 6,5 s bis zur Reaktion fuehlen
  // sich kaputt an. Das Display fragt die Liste ohnehin laufend ab, also
  // verlaengert jede Abfrage dieses Fenster - endet es, gilt wieder der
  // normale Takt, ganz ohne "Aus"-Kommando.
  void hurry() { hurryUntil_ = millis() + 6000; }

  // Hexadezimale ROM-Angabe (16 Zeichen) in 8 Bytes wandeln.
  static bool parseRom(const char* text, uint8_t result[8]);

  SensorStatus status;

 private:
  OneWire oneWire_;
  DallasTemperature dallas_;
  DeviceAddress detected_[8]{};
  uint8_t detectedCount_ = 0;
  bool conversionPending_ = false;
  uint32_t conversionStartedAt_ = 0, lastRequestAt_ = 0;
  // Wurden beim Start null Geraete gefunden, blieb es bis zum Neustart dabei.
  // Jetzt regelmaessige Neusuche mit Backoff.
  uint32_t rescanAt_ = 0;
  uint8_t scanFails_ = 0;
  uint32_t hurryUntil_ = 0;
  void scanBus();
  ClimateData climate_;
  uint8_t assignedOutside_[8]{};
  uint8_t assignedAwning_[8]{};
  ds18::Plaetze plaetze() const { return ds18::verteile(detected_, detectedCount_, assignedOutside_, assignedAwning_); }
};
