#include "VeDirect.h"

#include "Config.h"

void VeDirect::begin() {
  if (!config::solar::ENABLED) { status.fail("disabled"); return; }
  serial_.begin(config::solar::BAUD, SERIAL_8N1, config::pins::VEDIRECT_RX, -1);
  line_.reserve(40);
  status.fail("waiting for VE.Direct record");
}

const char* VeDirect::stateName(int value) {
  switch (value) {
    case 0: return "OFF"; case 2: return "FAULT"; case 3: return "BULK";
    case 4: return "ABSORPTION"; case 5: return "FLOAT"; case 6: return "STORAGE";
    case 7: return "EQUALIZE"; case 245: return "STARTING";
    default: return "UNKNOWN";
  }
}

void VeDirect::processLine(const String& line) {
  if (line.startsWith("PID\t")) {
    pending_ = SolarData{};
    receivingRecord_ = true;
  }
  const int separator = line.indexOf('\t');
  if (separator < 1) return;
  const String key = line.substring(0, separator);
  const String value = line.substring(separator + 1);
  if (key == "V") pending_.batteryVoltage = value.toFloat() / 1000.0F;
  else if (key == "I") pending_.current = value.toFloat() / 1000.0F;
  else if (key == "PPV") pending_.power = value.toFloat();
  else if (key == "VPV") pending_.pvVoltage = value.toFloat() / 1000.0F;
  else if (key == "CS") pending_.state = stateName(value.toInt());
}

void VeDirect::tick() {
  if (!config::solar::ENABLED) return;
  uint8_t budget = 96;
  while (budget-- && serial_.available()) {
    const char character = static_cast<char>(serial_.read());
    // Die VE.Direct-Pruefsumme deckt den GANZEN Block ab: die Summe aller Bytes
    // eines Blocks inklusive des Pruefsummen-Bytes ist 0 (mod 256). Deshalb
    // jedes Byte addieren und erst nach der Pruefung auf 0 zuruecksetzen.
    // (Vorher wurde checksum_ bei jeder Zeile genullt, die mit 'P' beginnt -
    // das traf nicht nur PID am Blockanfang, sondern auch PPV mitten im Block,
    // wodurch JEDER gueltige MPPT-Block verworfen wurde.)
    checksum_ += static_cast<uint8_t>(character);

    // Das Byte direkt nach "Checksum\t" ist die binaere Pruefsumme. Sie kann
    // jeden Wert annehmen - auch \n, \r oder \t. Es darf deshalb NICHT als
    // Zeilenende ausgewertet werden, sonst verschiebt ein Pruefsummen-Byte von
    // 0x0A/0x0D die Blockgrenze und beschaedigt zusaetzlich den Folgeblock.
    if (awaitingChecksumByte_) {
      awaitingChecksumByte_ = false;
      if (checksum_ == 0) { data_ = pending_; status.success(); }
      else status.fail("VE.Direct checksum failed");
      checksum_ = 0;
      line_ = "";
      receivingRecord_ = false;
      continue;
    }

    line_ += character;
    if (line_.length() > 120) { line_ = ""; receivingRecord_ = false; }
    if (line_ == "Checksum\t") { awaitingChecksumByte_ = true; continue; }
    if (character != '\n') continue;
    if (line_.endsWith("\r\n")) line_.remove(line_.length() - 2);
    else line_.remove(line_.length() - 1);
    processLine(line_);
    line_ = "";
  }
  if (status.updatedAt && status.ageMs() > config::solar::OFFLINE_MS) status.fail("VE.Direct timeout");
}
