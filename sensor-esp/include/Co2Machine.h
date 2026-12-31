#pragma once
// Ablauf des CO2-Sensors SCD41 ohne blockierendes Warten. Der Buszugriff kommt als
// Vorlagenparameter herein, damit der Ablauf am Rechner pruefbar ist (test_co2).
#include <stdint.h>
#include "BleLink.h"

namespace co2 {

constexpr uint32_t kSucheMs = 60000;       // Sensor fehlt: hoechstens so oft suchen
constexpr uint32_t kStopMs = 500;          // Datenblatt: stop_periodic_measurement
constexpr uint32_t kFrcMs = 400;           // Datenblatt: perform_forced_recalibration
constexpr uint32_t kAbfrageMs = 1000;
constexpr uint32_t kStummMs = 30000;       // so lange ohne Messwert = Fehler
constexpr uint32_t kFrcVorlaufMs = 180000; // mindestens 3 Minuten Messung vor dem Kalibrieren
constexpr uint16_t kFrcMin = 400, kFrcMax = 2000;

// Bus: bool probe(); bool stop(); bool start(bool asc); bool dataReady(bool&);
//      bool read(uint16_t&); void pressure(uint32_t pa); bool frcSend(uint16_t);
//      bool frcRead(); void found(); void missing();
template <class Bus>
class Machine {
 public:
  explicit Machine(Bus& bus) : bus_(bus) {}

  void begin(bool off, bool asc, uint32_t now) {
    off_ = off; asc_ = asc;
    state_ = off ? State::Off : State::Absent;
    nextSearch_ = now;
  }

  void configure(bool off, bool asc, uint32_t now) {
    const bool ascNeu = asc != asc_;
    off_ = off; asc_ = asc;
    if (off) {
      if (state_ != State::Off && state_ != State::Absent) bus_.stop();
      state_ = State::Off; ppm_ = 0; haveValue_ = false; lost_ = false;
    } else if (state_ == State::Off) {
      state_ = State::Absent; nextSearch_ = now;
    } else if (ascNeu && state_ == State::Running) {
      halt(State::Stopping, now);   // Einstellung geht nur im Ruhezustand
    }
    result(BLE_CMD_CO2_CONFIG, CO2_RESULT_OK);
  }

  void calibrate(uint16_t ppm, uint32_t now) {
    if (state_ == State::Off || state_ == State::Absent) { result(BLE_CMD_CO2_CALIBRATE, CO2_RESULT_NO_SENSOR); return; }
    if (state_ != State::Running) { result(BLE_CMD_CO2_CALIBRATE, CO2_RESULT_BUSY); return; }
    if (ppm < kFrcMin || ppm > kFrcMax) { result(BLE_CMD_CO2_CALIBRATE, CO2_RESULT_FAILED); return; }
    if (!haveValue_ || now - startedAt_ < kFrcVorlaufMs) { result(BLE_CMD_CO2_CALIBRATE, CO2_RESULT_TOO_EARLY); return; }
    frcPpm_ = ppm;
    halt(State::FrcStop, now);
  }

  // pressureHpa: Luftdruck am Ort (nicht auf Meereshoehe), 0 = unbekannt.
  void tick(uint32_t now, float pressureHpa) {
    switch (state_) {
      case State::Off: return;
      case State::Absent:
        if (static_cast<int32_t>(now - nextSearch_) < 0) return;
        if (bus_.probe() && bus_.stop()) { bus_.found(); state_ = State::Stopping; since_ = now; }
        else { bus_.missing(); nextSearch_ = now + kSucheMs; }
        return;
      case State::Stopping:
        if (now - since_ >= kStopMs) restart(now);
        return;
      case State::FrcStop:
        if (now - since_ < kStopMs) return;
        if (bus_.frcSend(frcPpm_)) { state_ = State::FrcWait; since_ = now; }
        else { result(BLE_CMD_CO2_CALIBRATE, CO2_RESULT_FAILED); restart(now); }
        return;
      case State::FrcWait:
        if (now - since_ < kFrcMs) return;
        result(BLE_CMD_CO2_CALIBRATE, bus_.frcRead() ? CO2_RESULT_OK : CO2_RESULT_FAILED);
        restart(now);
        return;
      case State::Running: break;
    }
    if (now - lastPoll_ < kAbfrageMs) return;
    lastPoll_ = now;
    bool ready = false;
    if (bus_.dataReady(ready) && ready) {
      if (pressureHpa > 700.0F && pressureHpa < 1200.0F) bus_.pressure(static_cast<uint32_t>(pressureHpa * 100.0F));
      uint16_t ppm = 0;
      if (bus_.read(ppm) && ppm > 0) { ppm_ = ppm; haveValue_ = true; lastValue_ = now; lastSign_ = now; lost_ = false; }
    }
    if (now - lastSign_ >= kStummMs) fail(now);
  }

  void report(uint32_t now, BleCo2& out) const {
    out = BleCo2{};
    out.version = CARAVAN_BLE_VERSION;
    const bool fresh = haveValue_ && now - lastValue_ < kStummMs + kFrcMs + kStopMs;
    out.state = state_ == State::Off ? CO2_STATE_OFF
              : state_ == State::Absent ? (lost_ ? CO2_STATE_ERROR : CO2_STATE_MISSING)
              : fresh ? CO2_STATE_READY : CO2_STATE_STARTING;
    out.ppm = out.state == CO2_STATE_READY ? ppm_ : 0;
    uint32_t age = haveValue_ ? (now - lastValue_) / 1000U : 0xFFFFU;
    out.ageS = age > 0xFFFEU && haveValue_ ? 0xFFFEU : static_cast<uint16_t>(age);
    out.mode = off_ ? 1 : 0;
    out.asc = asc_ ? 1 : 0;
    out.lastCmd = lastCmd_;
    out.result = result_;
    out.seq = seq_;
    uint32_t run = state_ == State::Running ? (now - startedAt_) / 1000U : 0;
    out.runS = run > 0xFFFFU ? 0xFFFFU : static_cast<uint16_t>(run);
  }

  uint8_t seq() const { return seq_; }

 private:
  enum class State : uint8_t { Off, Absent, Stopping, Running, FrcStop, FrcWait };

  void halt(State next, uint32_t now) {
    if (bus_.stop()) { state_ = next; since_ = now; }
    else fail(now);
  }
  void restart(uint32_t now) {
    if (!bus_.start(asc_)) { fail(now); return; }
    state_ = State::Running;
    startedAt_ = now; lastSign_ = now; lastPoll_ = now;
  }
  void fail(uint32_t now) {
    state_ = State::Absent;
    lost_ = true; haveValue_ = false;
    nextSearch_ = now + kSucheMs;
    bus_.missing();
  }
  void result(uint8_t cmd, uint8_t res) { lastCmd_ = cmd; result_ = res; ++seq_; }

  Bus& bus_;
  State state_ = State::Off;
  bool off_ = false, asc_ = true, haveValue_ = false, lost_ = false;
  uint32_t nextSearch_ = 0, since_ = 0, startedAt_ = 0, lastPoll_ = 0, lastValue_ = 0, lastSign_ = 0;
  uint16_t ppm_ = 0, frcPpm_ = 425;
  uint8_t lastCmd_ = 0, result_ = CO2_RESULT_NONE, seq_ = 0;
};

}  // namespace co2
