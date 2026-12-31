#pragma once
// SCD41 (CO2) am vorhandenen I2C-Bus. Nur aus dem Haupttask benutzen.
#include <SensirionI2cScd4x.h>
#include "Co2Machine.h"

class Co2Sensor {
 public:
  void begin(bool off, bool asc) { machine_.begin(off, asc, millis()); }
  void configure(bool off, bool asc) { machine_.configure(off, asc, millis()); }
  void calibrate(uint16_t ppm) { machine_.calibrate(ppm, millis()); }
  void tick(float pressureHpa) { machine_.tick(millis(), pressureHpa); }
  void report(BleCo2& out) const { machine_.report(millis(), out); }
  uint8_t seq() const { return machine_.seq(); }

 private:
  struct Bus {
    SensirionI2cScd4x lib;
    bool logged = false;
    bool probe();
    bool stop();
    bool start(bool asc);
    bool dataReady(bool& ready);
    bool read(uint16_t& ppm);
    void pressure(uint32_t pa);
    bool frcSend(uint16_t ppm);
    bool frcRead();
    void found();
    void missing();
  };
  Bus bus_;
  co2::Machine<Bus> machine_{bus_};
};
