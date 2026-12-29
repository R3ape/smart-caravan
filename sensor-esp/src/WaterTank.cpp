#include "WaterTank.h"

#include "Config.h"

void WaterTank::begin() {
  preferences_.begin("tank-cal", false);
  emptyMm_ = preferences_.getFloat("empty", config::water::EMPTY_DISTANCE_MM);
  fullMm_ = preferences_.getFloat("full", config::water::FULL_DISTANCE_MM);
  capacityLiters_ = preferences_.getFloat("capacity", config::water::CAPACITY_LITERS);
  serial_.begin(config::water::BAUD, SERIAL_8N1, config::pins::WATER_RX, config::pins::WATER_TX);
  status.fail(config::water::ENABLED ? "waiting for first A02YYUW frame" : "disabled");
}

bool WaterTank::calibrationValid(float emptyMm, float fullMm, float capacityLiters) {
  return isfinite(emptyMm) && isfinite(fullMm) && isfinite(capacityLiters) &&
         fabsf(emptyMm - fullMm) >= 20 && emptyMm >= 1 && emptyMm <= 3000 &&
         fullMm >= 1 && fullMm <= 3000 && capacityLiters >= 5 && capacityLiters <= 1000;
}

bool WaterTank::setCalibration(float emptyMm, float fullMm, float capacityLiters) {
  if (!calibrationValid(emptyMm, fullMm, capacityLiters)) return false;
  emptyMm_ = emptyMm;
  fullMm_ = fullMm;
  capacityLiters_ = capacityLiters;
  preferences_.putFloat("empty", emptyMm_);
  preferences_.putFloat("full", fullMm_);
  preferences_.putFloat("capacity", capacityLiters_);
  if (data_.distanceMm) store(data_.distanceMm);
  return true;
}

void WaterTank::store(uint16_t millimeters) {
  samples_[samplePosition_] = millimeters;
  samplePosition_ = (samplePosition_ + 1) % 5;
  sampleCount_ = sampleCount_ < 5 ? sampleCount_ + 1 : 5;
  uint16_t sorted[5];
  memcpy(sorted, samples_, sampleCount_ * sizeof(uint16_t));
  for (uint8_t first = 0; first < sampleCount_; ++first)
    for (uint8_t second = first + 1; second < sampleCount_; ++second)
      if (sorted[second] < sorted[first]) { const uint16_t swap = sorted[first]; sorted[first] = sorted[second]; sorted[second] = swap; }
  data_.distanceMm = sorted[sampleCount_ / 2];
  const float range = fullMm_ - emptyMm_;
  data_.percent = constrain((data_.distanceMm - emptyMm_) * 100.0F / range, 0.0F, 100.0F);
  data_.liters = capacityLiters_ * data_.percent / 100.0F;
  status.success();
}

// Messfenster und Anzeigewerte leeren: nach einer Phase ohne verwertbare Werte soll weder ein alter
// Fuellstand weiterlaufen noch der Mittelwert mit veralteten Messungen gebildet werden.
void WaterTank::invalidate() {
  sampleCount_ = 0;
  samplePosition_ = 0;
  data_ = WaterData{};
}

void WaterTank::tick() {
  if (!config::water::ENABLED) return;
  while (serial_.available()) {
    uint16_t distance = 0;
    const waterframe::Result r = stream_.feed(serial_.read(), config::water::MIN_VALID_MM,
                                              config::water::MAX_VALID_MM, distance);
    if (r == waterframe::Result::None) continue;
    health_.onResult(r, millis());
    if (r == waterframe::Result::Ok) store(distance);   // setzt den Status auf online
    else if (r == waterframe::Result::TooClose) deadMm_ = distance;
  }
  switch (health_.state(millis())) {
    case waterframe::State::Valid:
      break;   // store() hat Status und Werte gesetzt
    case waterframe::State::Implausible:
      // Der Sensor antwortet, aber seit mehreren Sekunden nur ausserhalb des Messbereichs. Online bleiben.
      if (waterframe::fillFor(waterframe::State::Implausible, health_.lastBad()) == waterframe::Fill::FullDeadZone) {
        // Totzone: der Spiegel steht ueber der Voll-Marke, der Tank ist voll. Fuellstand 100 % anzeigen; die
        // Rohentfernung (unter der Untergrenze) geht mit, daran erkennt das Display den Hinweis "Totzone".
        sampleCount_ = 0; samplePosition_ = 0;
        data_.percent = 100.0F;
        data_.liters = capacityLiters_;
        data_.distanceMm = deadMm_;
        status.online = true;
        status.error = "A02YYUW dead zone (tank full)";
      } else {
        // Kein Echo bzw. Wert weit ausserhalb: kein Fuellstand. Das Display zeigt "unplausibler Messwert".
        invalidate();
        status.online = true;
        status.error = "implausible A02YYUW distance";
      }
      break;
    case waterframe::State::Offline:
      status.fail(health_.lastBad() == waterframe::Result::Checksum ? "A02YYUW checksum failed" : "A02YYUW timeout");
      break;
    case waterframe::State::Waiting:
      if (health_.lastBad() == waterframe::Result::Checksum) status.fail("A02YYUW checksum failed");
      break;
  }
}
