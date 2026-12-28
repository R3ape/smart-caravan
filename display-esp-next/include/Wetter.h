#pragma once
// Wettertendenz aus dem Luftdruck und Druck auf Meereshoehe.
//
// Das ist eine Tendenz, keine Vorhersage: gemessen wird, wie sich der Luftdruck
// vor Ort in den letzten Stunden veraendert hat. Faellt er, kommt meist
// schlechteres Wetter, steigt er, meist besseres. Der absolute Druck eines
// BME280/BMP280 ist nur auf etwa 1 hPa genau; die Aenderung messen sie viel
// genauer, deshalb eignet sich der Trend.
//
// Der Trend wird immer aus dem Druck VOR ORT gebildet. Die Hoehe wirkt nur auf die
// Anzeige "Druck auf Meereshoehe"; eine spaeter geaenderte Hoehe verfaelscht den
// Verlauf also nicht. Reine Rechenlogik ohne Arduino-Abhaengigkeit (Hosttest).

#include <cmath>
#include <cstdint>

namespace wetter {

constexpr int   kHoeheUnbekannt = -9999;
constexpr int   kHoeheMin = -400;     // Tote-Meer-Niveau und tiefer Polder
constexpr int   kHoeheMax = 5000;

// Druck auf Meereshoehe aus dem gemessenen Druck und der Hoehe (Standardatmosphaere).
// So geben Wetterdienste den Luftdruck an; er laesst sich mit dem Wetterbericht vergleichen.
inline float meereshoehe(float stationHPa, int hoeheM) {
  if (!std::isfinite(stationHPa) || hoeheM == kHoeheUnbekannt) return NAN;
  const double x = 1.0 - static_cast<double>(hoeheM) / 44330.0;
  if (x <= 0.0) return NAN;
  return static_cast<float>(stationHPa / std::pow(x, 5.255));
}

enum class Tendenz : uint8_t {
  Unbekannt = 0,
  SchnellSchlechter,   // Druck faellt schnell
  Schlechter,
  Gleich,
  Besser,
};

struct Ergebnis {
  Tendenz tendenz = Tendenz::Unbekannt;
  float   dp3 = NAN;      // Druckaenderung in hPa je 3 Stunden (negativ = faellt)
  int32_t spanS = 0;      // wie lange die Messung zurueckreicht
};

// Schwellen in hPa je 3 Stunden. Der Tagesgang des Luftdrucks (die "Atmosphaerische
// Gezeit") betraegt in Mitteleuropa bis etwa 1 hPa, deshalb liegt die Grenze darueber.
constexpr float kGrenzeAenderung = 1.5F;
constexpr float kGrenzeSchnell   = 4.0F;

class Druckverlauf {
 public:
  static constexpr int     kMax = 28;            // 28 x 10 min = ueber 4,5 Stunden
  static constexpr int32_t kAbstandS = 600;      // ein Wert alle 10 Minuten
  static constexpr int32_t kFensterS = 10800;    // die letzten 3 Stunden zaehlen
  static constexpr int32_t kLuckeS = 3600;       // groessere Luecke: Verlauf verwerfen
  static constexpr int32_t kMinSpanS = 3600;     // frueher als nach einer Stunde keine Aussage
  static constexpr int     kMinProben = 6;
  static constexpr float   kSprungHPa = 6.0F;    // so viel in 10 min: Fahrt/Sensorfehler, kein Wetter
  static constexpr float   kMinHPa = 300.0F, kMaxHPa = 1100.0F;

  void leeren() { n_ = 0; kopf_ = 0; }
  int  anzahl() const { return n_; }

  // Nimmt einen Messwert auf, hoechstens einen je 10 Minuten. Gibt true zurueck,
  // wenn er gespeichert wurde. Zeiten in Sekunden, nur aufsteigend.
  bool add(int32_t tS, float hPa) {
    if (!std::isfinite(hPa) || hPa < kMinHPa || hPa > kMaxHPa) return false;
    if (n_ > 0) {
      const Probe& l = at(n_ - 1);
      if (tS < l.t) return false;
      if (tS - l.t < kAbstandS) return false;
      if (tS - l.t > kLuckeS) leeren();
      else if (std::fabs(hPa - l.p) > kSprungHPa) leeren();   // Hoehenwechsel oder Fehlmessung
    }
    if (n_ < kMax) { proben_[(kopf_ + n_) % kMax] = {tS, hPa}; ++n_; }
    else { proben_[kopf_] = {tS, hPa}; kopf_ = (kopf_ + 1) % kMax; }
    return true;
  }

  // Tendenz der letzten drei Stunden: Ausgleichsgerade durch die Messwerte,
  // hochgerechnet auf 3 Stunden.
  Ergebnis bewerte(int32_t jetztS) const {
    Ergebnis r;
    double st = 0, sp = 0; int m = 0;
    int32_t t0 = 0, t1 = 0;
    for (int i = 0; i < n_; ++i) {
      const Probe& q = at(i);
      if (q.t < jetztS - kFensterS - 600) continue;
      if (m == 0) t0 = q.t;
      t1 = q.t; st += q.t - t0; sp += q.p; ++m;
    }
    r.spanS = m ? t1 - t0 : 0;
    if (m < kMinProben || r.spanS < kMinSpanS) return r;
    const double tm = st / m, pm = sp / m;
    double sxy = 0, sxx = 0;
    for (int i = 0; i < n_; ++i) {
      const Probe& q = at(i);
      if (q.t < jetztS - kFensterS - 600) continue;
      const double dt = (q.t - t0) - tm;
      sxy += dt * (q.p - pm); sxx += dt * dt;
    }
    if (sxx <= 0) return r;
    r.dp3 = static_cast<float>(sxy / sxx * 10800.0);
    if (r.dp3 <= -kGrenzeSchnell)        r.tendenz = Tendenz::SchnellSchlechter;
    else if (r.dp3 <= -kGrenzeAenderung) r.tendenz = Tendenz::Schlechter;
    else if (r.dp3 >= kGrenzeAenderung)  r.tendenz = Tendenz::Besser;
    else                                 r.tendenz = Tendenz::Gleich;
    return r;
  }

 private:
  struct Probe { int32_t t; float p; };
  const Probe& at(int i) const { return proben_[(kopf_ + i) % kMax]; }
  Probe proben_[kMax] = {};
  int n_ = 0, kopf_ = 0;
};

}  // namespace wetter
