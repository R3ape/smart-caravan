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

void WaterTank::tick() {
  if (!config::water::ENABLED) return;
  while (serial_.available()) {
    const uint8_t value = serial_.read();
    if (framePosition_ == 0 && value != 0xFF) continue;
    frame_[framePosition_++] = value;
    if (framePosition_ < 4) continue;
    framePosition_ = 0;
    if (static_cast<uint8_t>(frame_[0] + frame_[1] + frame_[2]) != frame_[3]) { status.fail("A02YYUW checksum failed"); continue; }
    const uint16_t distance = (static_cast<uint16_t>(frame_[1]) << 8) | frame_[2];
    if (distance < config::water::MIN_VALID_MM || distance > config::water::MAX_VALID_MM) { status.fail("implausible A02YYUW distance"); continue; }
    store(distance);
  }
  if (status.updatedAt && status.ageMs() > 5000) status.fail("A02YYUW timeout");
}
