#pragma once

#include "Types.h"

class VeDirect {
 public:
  void begin();
  void tick();
  const SolarData& data() const { return data_; }
  SensorStatus status;

 private:
  // UART1 is dedicated to VE.Direct. UART2 belongs to the A02YYUW tank sensor.
  HardwareSerial serial_{1};
  String line_;
  uint8_t checksum_ = 0;
  bool receivingRecord_ = false;
  // Das naechste Byte ist die binaere Pruefsumme (folgt direkt auf "Checksum\t")
  // und darf nicht als Zeichen/Zeilenende interpretiert werden.
  bool awaitingChecksumByte_ = false;
  SolarData pending_;
  SolarData data_;
  void processLine(const String& line);
  static const char* stateName(int value);
};
