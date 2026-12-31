#pragma once
#include <cmath>

#include <stdint.h>
#include "BleLink.h"

struct Telemetry {
  bool sensorOnline = false;
  bool simulation = false;
  // Pro-Modul-Online-Bitmaske (Spiegel von BleTelemetry.online, BLE_ONLINE_*).
  // Der Sensor-ESP kennt den Zustand jedes Sensors bereits; bis hierher wurde er
  // verworfen. Wird nun durchgereicht, damit Display + Status-Center pro Modul
  // "verbunden / offline" unterscheiden koennen statt nur den Gesamtlink.
  uint16_t moduleOnline = 0;
  // millis() des zuletzt empfangenen Telemetrie-Pakets (Sensor sendet 1 Hz).
  // Basis fuer die Heartbeat-Auswertung ONLINE/INSTABIL/OFFLINE. 0 = nie empfangen.
  uint32_t lastSensorMs = 0;
  float pitchMm = 0, rollMm = 0, rawPitchDeg = 0, rawRollDeg = 0;
  float insideC = 0, outsideC = 0, awningC = 0;
  // Innen 1 kann aus zwei Sensoren kommen (siehe Innen.h). insideC/humidity/pressure sind
  // das ERGEBNIS nach der gewaehlten Regel; die Rohwerte stehen hier daneben.
  float boxInsideC = NAN, boxHumidity = NAN, boxPressure = NAN;      // Sensor-Box
  float dispInsideC = NAN, dispHumidity = NAN, dispPressure = NAN;   // Sensor am Display
  bool dispInsideOk = false;       // Display-Sensor liefert aktuell brauchbare Werte
  uint8_t dispInsideTyp = 0;       // 0 keiner, 1 BMP280, 2 BME280
  uint8_t dispInsideAdr = 0;       // I2C-Adresse des erkannten Bausteins
  // CO2-Sensor der Sensor-Box (eigene BLE-Kennlinie). co2Known = false bei aelterer Sensor-Firmware.
  bool co2Known = false;
  uint8_t co2State = CO2_STATE_MISSING, co2Mode = 0, co2Asc = 1, co2LastCmd = 0, co2Result = 0, co2Seq = 0;
  uint8_t co2Level = 0;            // 0 gruen, 1 orange, 2 rot (mit Hysterese)
  uint16_t co2Ppm = 0, co2AgeS = 0xFFFF, co2RunS = 0;
  uint8_t innenModus = 0;          // innen::Modus
  float feuchteTempC = NAN;        // Temperatur des Sensors, der humidity gemessen hat (NAN = insideC)
  float waterLiters = 0, waterPercent = 0, waterDistanceMm = 0;
  float batteryV = 0, batterySoc = 0, batteryA = 0;
  float solarW = 0, shoreW = 0, shoreKwh = 0;
  bool shoreConfigured = false;  // Shelly-Host hinterlegt?
  bool shoreOnline = false;      // Shelly beim letzten Poll erreichbar?
  float shoreVoltage = 0;        // Netzspannung vom Shelly (V), 0 = unbekannt
  float shoreCurrent = 0;        // Netzstrom vom Shelly (A), 0 = unbekannt
  bool shoreCurrentKnown = false;
  float shoreFreq = 0;           // Netzfrequenz vom Shelly (Hz), 0 = unbekannt
  float energyPricePerKwh = 0.39F, shoreCostToday = 0;
  // Energie getrennt fuehren: shoreKwh ist der LEBENSDAUER-Zaehler des Geraets,
  // shoreKwhToday der Verbrauch seit Mitternacht, shoreKwhTrip seit "Neuer
  // Urlaub". Nur shoreKwhToday geht in die Kostenanzeige.
  float shoreKwhToday = 0, shoreKwhTrip = 0;
  bool tripActive = false;
  uint32_t tripStartEpoch = 0, tripStopEpoch = 0;
  // Wasser und Gas seit Reisebeginn (Summe der Abnahmen des Fuellstands, siehe Verbrauch.h).
  // "Known" heisst: in diesem Urlaub gab es mindestens einen brauchbaren Messwert.
  float tripWaterL = 0, tripGasKg = 0;
  bool tripWaterKnown = false, tripGasKnown = false;
  bool shoreDayKnown = false;    // false = keine NTP-Zeit, "heute" = seit Start
  uint8_t shoreGeneration = 0;   // 1 = Gen1 (Wattminuten), 2 = Gen2 (Wattstunden)
  double shoreRawCounter = 0;    // Rohwert des Geraetezaehlers (Diagnose)
  float tankEmptyMm = 630, tankFullMm = 82, tankCapacityL = 120;
  float vehicleLengthMm = 7600, vehicleWidthMm = 2300;
  // Zusatzmodule: Hardware noch offen -> "known" bleibt false, UI zeigt Platzhalter.
  float gasPercent = 0;
  bool gasKnown = false;
  bool doorOpen = false;
  bool doorKnown = false;
  char sensorFirmware[12] = "";
  float sensorHeapFreeKb = 0;  // freier Heap des Sensor-ESP (KB), 0 = unbekannt
  // Detailwerte fuer die Popouts
  float pitchDeg = 0, rollDeg = 0;
  float humidity = 0, pressure = 0;
  float batteryPower = 0, batteryTemp = 0, cellMin = 0, cellMax = 0, cellDiff = 0;
  float batteryRemainAh = 0, batteryFullAh = 0;  // Rest-/Nennkapazitaet (Restlaufzeit)
  uint16_t batteryCycles = 0;
  uint8_t cellCount = 0;
  bool batteryCharging = false, batteryDischarging = false;
  float solarA = 0, solarPvV = 0, solarBattV = 0;
  uint8_t solarState = 0;  // BLE_SOLAR_*
  // Reserve fuer weitere Sensoren
  float gasKg = 0;
  bool gasKgKnown = false;
  // Gas-Bericht des Sensors (Protokollfassung 9). gasReportKnown = false heisst:
  // aelterer Sensor oder noch nichts empfangen - dann gelten nur die Felder oben.
  bool gasReportKnown = false;
  uint8_t gasSource = 0;         // GAS_SRC_* (wirksame Quelle am Sensor)
  uint8_t gasFlags = 0;          // GAS_FLAG_*
  uint8_t gasQuality = 0;        // Mopeka-Messqualitaet 0..3
  uint8_t gasHardwareId = 0;
  uint16_t gasAgeS = 0xFFFF;     // Sekunden seit der letzten guten Messung
  int8_t gasTempC = 0, gasRssi = 0;
  uint16_t gasSensorMilliV = 0;  // Mopeka-Batterie; beim Senso4s Prozent (0xFFFF = unbekannt)
  uint8_t gasOp = 0;             // Senso4s: Ergebnis der letzten Verbindungsaktion (BleLink.h)
  float gasHeightMm = 0, gasEmptyMm = 0, gasFullMm = 0, gasFillKg = 0;
  // HX711-Rohwert. Kommt auch unkalibriert, damit sich die Waage am Display
  // einrichten laesst - siehe deviceGasCalibrate().
  float gasRaw = 0;
  float gasScale = 0;   // Rohwerte je kg; 0 oder 1 = nicht kalibriert
  float levelLearnDeg = 0;  // eingelernte Einbaulage; 0 = nicht eingelernt
  uint16_t levelLearnRevision = 0;
  uint8_t levelLearnState = 0;
  float levelMotionDeg = 0;
  float levelRequiredDeg = 0;
  uint8_t bmsDiag = 0;    // BMS_DIAG_*: Grund, warum das BMS keine Daten liefert (0 = unbekannt)
  uint8_t solarDiag = 0;  // SOLAR_DIAG_*: dasselbe fuer Victron per BLE
  float fill2Percent = 0;
  bool fill2Known = false;
};

// Nur ein frischer Messwert zaehlt.
inline bool co2Gueltig(const Telemetry& t) {
  return t.sensorOnline && t.co2Known && t.co2State == CO2_STATE_READY && t.co2AgeS <= 60;
}
