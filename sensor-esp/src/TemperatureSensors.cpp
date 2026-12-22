#include "TemperatureSensors.h"

#include <string.h>

#include "Config.h"

TemperatureSensors::TemperatureSensors() : oneWire_(config::pins::ONEWIRE), dallas_(&oneWire_) {}

void TemperatureSensors::begin() {
  if (!config::climate::DS18B20_ENABLED) { status.fail("disabled"); return; }
  dallas_.begin();
  dallas_.setWaitForConversion(false);
  scanBus();
}

// Bus absuchen und ROM-Adressen merken. Die Zuordnung Aussen/Vorzelt haengt an
// den ROM-Adressen, NICHT an der Busreihenfolge - die kann sich beim
// Wiederanlauf aendern und wuerde sonst die Fuehler vertauschen.
void TemperatureSensors::scanBus() {
  const uint8_t gefunden = dallas_.getDeviceCount();
  detectedCount_ = gefunden > 8 ? 8 : gefunden;
  for (uint8_t index = 0; index < detectedCount_; ++index) dallas_.getAddress(detected_[index], index);
  if (detectedCount_ == 0) {
    if (scanFails_ < 5) ++scanFails_;
    const uint32_t ms = 5000u << (scanFails_ > 4 ? 4 : scanFails_ - 1);
    rescanAt_ = millis() + (ms > 60000u ? 60000u : ms);
    status.fail("no DS18B20 found");
    return;
  }
  scanFails_ = 0; rescanAt_ = 0;
  Serial.printf("DS18B20 gefunden: %u (ROMs: %s)\n", detectedCount_, discoveredRoms().c_str());
  if (!isAssigned()) status.fail("DS18B20 nicht zugeordnet - am Display zuweisen");
  else status.success();
}

bool TemperatureSensors::parseRom(const char* text, uint8_t result[8]) {
  if (!text || strlen(text) != 16) return false;
  for (uint8_t index = 0; index < 8; ++index) {
    char part[3] = {text[index * 2], text[index * 2 + 1], 0};
    char* end = nullptr;
    const long number = strtol(part, &end, 16);
    if (*end != 0 || number < 0 || number > 255) return false;
    result[index] = static_cast<uint8_t>(number);
  }
  return true;
}

namespace {
bool romLeer(const uint8_t rom[8]) {
  for (uint8_t i = 0; i < 8; ++i) if (rom[i]) return false;
  return true;
}
}  // namespace

void TemperatureSensors::setAssignment(const uint8_t outside[8], const uint8_t awning[8]) {
  memcpy(assignedOutside_, outside, 8);
  memcpy(assignedAwning_, awning, 8);
}

bool TemperatureSensors::isAssigned() const {
  return !romLeer(assignedOutside_) && !romLeer(assignedAwning_);
}

const uint8_t* TemperatureSensors::romAt(uint8_t index) const {
  return index < detectedCount_ ? detected_[index] : nullptr;
}

float TemperatureSensors::tempAt(uint8_t index) {
  return index < detectedCount_ ? dallas_.getTempC(detected_[index]) : DEVICE_DISCONNECTED_C;
}

// Zugeordnete Adresse bevorzugen. Ohne Zuordnung ersatzweise die Busreihenfolge,
// damit ueberhaupt ein Wert erscheint - dann koennen die beiden Fuehler nach
// einem Wiederanlauf allerdings vertauscht sein. Genau deshalb gibt es die
// Zuordnung am Display.
float TemperatureSensors::readAssigned(const uint8_t rom[8], uint8_t fallbackIndex) {
  if (!romLeer(rom)) {
    DeviceAddress adresse;
    memcpy(adresse, rom, 8);
    return dallas_.getTempC(adresse);
  }
  return fallbackIndex < detectedCount_ ? dallas_.getTempC(detected_[fallbackIndex]) : DEVICE_DISCONNECTED_C;
}

void TemperatureSensors::tick() {
  if (!config::climate::DS18B20_ENABLED) return;
  const uint32_t now = millis();
  if (detectedCount_ == 0) {
    if (rescanAt_ && static_cast<int32_t>(now - rescanAt_) >= 0) { dallas_.begin(); scanBus(); }
    return;
  }
  // 800 ms ist die Wandlungszeit selbst - schneller geht es nicht, und ein
  // kuerzeres Intervall wuerde nur ins Leere laufen.
  const uint32_t takt = (hurryUntil_ && static_cast<int32_t>(now - hurryUntil_) < 0)
                            ? 900u
                            : config::climate::DS18B20_SAMPLE_MS;
  if (!conversionPending_ && now - lastRequestAt_ >= takt) {
    dallas_.requestTemperatures();
    conversionPending_ = true;
    conversionStartedAt_ = now;
    lastRequestAt_ = now;
  }
  if (!conversionPending_ || now - conversionStartedAt_ < 800) return;
  conversionPending_ = false;
  climate_.outside = readAssigned(assignedOutside_, 0);
  climate_.awning = readAssigned(assignedAwning_, 1);
  if (climate_.outside == DEVICE_DISCONNECTED_C || climate_.awning == DEVICE_DISCONNECTED_C) {
    status.fail("DS18B20 disconnected or missing");
    if (scanFails_ < 5) ++scanFails_;
    rescanAt_ = now + 10000;     // Bus neu absuchen, Fuehler koennte gewechselt sein
    detectedCount_ = 0;
  } else if (!isAssigned()) {
    // Werte kommen trotzdem (ueber die Busreihenfolge), aber sie koennen
    // vertauscht sein - deshalb kein "success".
    status.fail("DS18B20 nicht zugeordnet - am Display zuweisen");
  } else status.success();
}

String TemperatureSensors::discoveredRoms() const {
  String result;
  for (uint8_t index = 0; index < detectedCount_; ++index) {
    if (index) result += ',';
    for (uint8_t byte = 0; byte < 8; ++byte) {
      if (detected_[index][byte] < 16) result += '0';
      result += String(detected_[index][byte], HEX);
    }
  }
  result.toUpperCase();
  return result;
}
