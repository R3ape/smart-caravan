#pragma once

#include <cmath>
#include <cstdint>

// Reine Mathematik der Einbaulagen-Kalibrierung. Die Messfenster enthalten nur
// ruhende, bereits normalisierte Schwerkraftvektoren aus dem Lagesensor.
namespace level_learning {
constexpr float kRadToDeg = 57.2957795F;

struct Snapshot {
  float gravity[3]{};
  float noiseDeg = 0;
  uint8_t count = 0;
};

enum class SampleResult : uint8_t { Ready, NotReady, Unstable };

// Fuer die Anzeige: kurze Glaettung gegen das Rauschen des Beschleunigungssensors.
// Ein echter langsamer Lagewechsel wird weiter verfolgt; ein driftender
// Fusionswinkel darf daher gar nicht erst als Eingabe verwendet werden.
class SmoothedGravity {
 public:
  const float* push(const float g[3]) {
    constexpr float kNewSample = 0.20F;  // bei 5 Hz etwa eine Sekunde Einschwingzeit
    if (!ready_) {
      for (int i = 0; i < 3; ++i) value_[i] = g[i];
      ready_ = true;
    } else {
      for (int i = 0; i < 3; ++i)
        value_[i] = (1.0F - kNewSample) * value_[i] + kNewSample * g[i];
      const float length = std::sqrt(value_[0]*value_[0] + value_[1]*value_[1] + value_[2]*value_[2]);
      if (std::isfinite(length) && length > 0.5F)
        for (float& component : value_) component /= length;
    }
    return value_;
  }

 private:
  float value_[3]{};
  bool ready_ = false;
};

class GravityWindow {
 public:
  void push(const float g[3], uint32_t now) {
    for (int i = 0; i < 3; ++i) samples_[next_][i] = g[i];
    times_[next_] = now;
    next_ = (next_ + 1) % kCapacity;
    if (count_ < kCapacity) ++count_;
  }

  SampleResult snapshot(uint32_t now, Snapshot& out) const {
    out = Snapshot{};
    if (count_ < kMinSamples) return SampleResult::NotReady;
    const uint8_t newest = (next_ + kCapacity - 1) % kCapacity;
    if (now - times_[newest] > 1000) return SampleResult::NotReady;
    float mean[3]{};
    for (uint8_t i = 0; i < kCapacity && i < count_; ++i) {
      const uint8_t at = (next_ + kCapacity - 1 - i) % kCapacity;
      if (now - times_[at] > 3500) break;
      for (int j = 0; j < 3; ++j) mean[j] += samples_[at][j];
      ++out.count;
    }
    if (out.count < kMinSamples) return SampleResult::NotReady;
    const float length = norm(mean);
    if (!std::isfinite(length) || length < 0.5F) return SampleResult::Unstable;
    for (int j = 0; j < 3; ++j) out.gravity[j] = mean[j] / length;
    float variance = 0;
    for (uint8_t i = 0; i < out.count; ++i) {
      const uint8_t at = (next_ + kCapacity - 1 - i) % kCapacity;
      for (int j = 0; j < 3; ++j) {
        const float d = samples_[at][j] - out.gravity[j];
        variance += d * d;
      }
    }
    out.noiseDeg = std::sqrt(variance / out.count) * kRadToDeg;
    return out.noiseDeg <= 0.40F ? SampleResult::Ready : SampleResult::Unstable;
  }

 private:
  static constexpr uint8_t kCapacity = 16;
  static constexpr uint8_t kMinSamples = 8;
  float samples_[kCapacity][3]{};
  uint32_t times_[kCapacity]{};
  uint8_t next_ = 0;
  uint8_t count_ = 0;

  static float norm(const float v[3]) {
    return std::sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
  }
};

struct Axes {
  float up[3]{};
  float front[3]{};
  float right[3]{};
};

inline void invertHorizontal(Axes& axes) {
  for (int i = 0; i < 3; ++i) {
    axes.front[i] = -axes.front[i];
    axes.right[i] = -axes.right[i];
  }
}

class Learner {
 public:
  bool hasReference() const { return hasReference_; }
  void clearReference() { hasReference_ = false; }
  void reference(const Snapshot& sample) { reference_ = sample; hasReference_ = true; }

  float motion(const Snapshot& sample, float& requiredDeg) const {
    requiredDeg = 0;
    if (!hasReference_ || !reference_.count || !sample.count) return 0;
    requiredDeg = 0.30F;
    const float uncertainty = 5.0F * std::sqrt(
        reference_.noiseDeg * reference_.noiseDeg / reference_.count +
        sample.noiseDeg * sample.noiseDeg / sample.count);
    if (uncertainty > requiredDeg) requiredDeg = uncertainty;
    const float up[3] = {-reference_.gravity[0], -reference_.gravity[1], -reference_.gravity[2]};
    float delta[3];
    for (int i = 0; i < 3; ++i) delta[i] = sample.gravity[i] - reference_.gravity[i];
    const float vertical = dot(delta, up);
    for (int i = 0; i < 3; ++i) delta[i] -= vertical * up[i];
    float length = norm(delta);
    if (length > 1) length = 1;
    return std::asin(length) * kRadToDeg;
  }

  bool fromMotion(const Snapshot& sample, Axes& out, float& measuredDeg,
                  float& requiredDeg) {
    if (!hasReference_) return false;
    measuredDeg = motion(sample, requiredDeg);
    if (measuredDeg < requiredDeg) return false;
    for (int i = 0; i < 3; ++i) out.up[i] = -reference_.gravity[i];
    float delta[3];
    for (int i = 0; i < 3; ++i) delta[i] = sample.gravity[i] - reference_.gravity[i];
    const float vertical = dot(delta, out.up);
    for (int i = 0; i < 3; ++i) delta[i] -= vertical * out.up[i];
    const float length = norm(delta);
    if (length < 0.001F) return false;
    for (int i = 0; i < 3; ++i) out.front[i] = delta[i] / length;
    cross(out.front, out.up, out.right);
    hasReference_ = false;
    return true;
  }

  // axis: 0..5 = +X, -X, +Y, -Y, +Z, -Z im Sensorsystem.
  bool fromAxis(uint8_t axis, Axes& out) {
    if (!hasReference_ || axis > 5) return false;
    for (int i = 0; i < 3; ++i) out.up[i] = -reference_.gravity[i];
    float chosen[3]{};
    chosen[axis / 2] = axis % 2 ? -1.0F : 1.0F;
    const float vertical = dot(chosen, out.up);
    for (int i = 0; i < 3; ++i) chosen[i] -= vertical * out.up[i];
    const float length = norm(chosen);
    if (length < 0.5F) return false;  // gewaehlte Achse zeigt fast nach oben
    for (int i = 0; i < 3; ++i) out.front[i] = chosen[i] / length;
    cross(out.front, out.up, out.right);
    hasReference_ = false;
    return true;
  }

 private:
  Snapshot reference_{};
  bool hasReference_ = false;

  static float dot(const float a[3], const float b[3]) {
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
  }
  static float norm(const float v[3]) { return std::sqrt(dot(v, v)); }
  static void cross(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1]*b[2] - a[2]*b[1];
    out[1] = a[2]*b[0] - a[0]*b[2];
    out[2] = a[0]*b[1] - a[1]*b[0];
  }
};
}  // namespace level_learning
