#pragma once

#include <Adafruit_BME280.h>
#include <Adafruit_BMP280.h>
#include <Adafruit_BNO055.h>
#include "SparkFun_BNO080_Arduino_Library.h"
#include <Preferences.h>
#include "Config.h"
#include "LevelLearning.h"
#include "LageRechnung.h"
#include "Types.h"

class I2cSensors {
 public:
  void begin();
  void tick();
  void zeroLevel();

  // --- Einbaulage einlernen -------------------------------------------------
  // Der Nullpunkt zieht nur einen VERSATZ ab. Sitzt das Modul verdreht, gekippt
  // oder kopfueber, sind damit weder vertauschte Achsen noch ein falsches
  // Vorzeichen zu heilen. Deshalb werden die Achsen eingelernt:
  //
  //   Schritt 1, waagerecht      -> wo OBEN ist
  //   Schritt 2, leicht vorn angehoben -> wo VORN ist; alternativ Sensorachse waehlen
  //
  // Aus der Schwerkraft allein ist "vorn" nicht ableitbar - im Stand weiss der
  // Baustein nur, wo unten ist. Ob die waagerechte Achse zur Deichsel oder zur
  // Seite zeigt, ist physikalisch nicht unterscheidbar. Genau dafuer der
  // zweite Schritt.
  bool lernWaagerecht();
  // Rueckgabe: die gemessene Aenderung in Grad. Unter der Mindestschwelle wird
  // NICHT gelernt und 0 zurueckgegeben - eine zu kleine Anhebung laege im
  // Rauschen und ergaebe eine zufaellige Richtung.
  float lernVorn();
  bool lernManuell(uint8_t achse);  // 0..5 = +X, -X, +Y, -Y, +Z, -Z
  bool lernRichtungenUmkehren();
  bool lageGelernt() const { return gelernt_; }
  float lernGrad() const { return lernGrad_; }
  uint16_t lernRevision() const { return lernRevision_; }
  uint8_t lernStatus() const { return lernStatus_; }
  float lernBewegungGrad() const { return lernBewegungGrad_; }
  float lernMinimumGrad() const { return lernMinimumGrad_; }
  // Werkseinstellungen: eigenen NVS-Namensraum ("level-zero") leeren.
  void clearStored() { preferences_.clear(); }
  static bool dimensionsValid(float lengthMm, float widthMm);
  bool setDimensions(float lengthMm, float widthMm);
  float vehicleLengthMm() const { return lengthMm_; }
  float vehicleWidthMm() const { return widthMm_; }
  float zeroRollDegrees() const { return xZero_; }
  float zeroPitchDegrees() const { return yZero_; }
  const LevelData& level() const { return level_; }
  const ClimateData& climate() const { return climate_; }
  // true = BME280 (mit Luftfeuchte), false = BMP280 (ohne).
  bool hatLuftfeuchte() const { return istBme_; }
  // Fuer die Diagnose: welcher Lagesensor gefunden wurde.
  const char* lageBaustein() const {
    return lageTyp_ == LageTyp::Bno055 ? "BNO055"
           : lageTyp_ == LageTyp::Bno08x ? "BNO08x" : "keiner";
  }
  SensorStatus levelStatus, bmeStatus;

 private:
  // Zwei Bausteine, ein Zweck. Module mit dem Aufdruck "GY-BNO055" tragen
  // haeufig einen BNO08x - erkennbar an der Adresse (0x4A/0x4B statt
  // 0x28/0x29) und daran, dass er KEINE Register kennt, sondern das
  // paketbasierte SHTP spricht. Welcher es ist, entscheidet der Bus.
  enum class LageTyp : uint8_t { Keiner, Bno055, Bno08x };
  LageTyp lageTyp_ = LageTyp::Keiner;
  Adafruit_BNO055 bno_{55, config::level::BNO055_ADDRESS};
  BNO080 bno08x_;
  // Beide Bausteine werden unterstuetzt: HW-611-Module werden als BME280
  // verkauft, tragen aber meist einen BMP280. Welcher es ist, entscheidet
  // die Bausteinkennung beim Start - nicht die Aufschrift.
  Adafruit_BME280 bme_;
  Adafruit_BMP280 bmp_;
  bool istBme_ = false;    // false = BMP280, dann gibt es keine Luftfeuchte
  uint8_t bmeAdresse_ = 0;
  Preferences preferences_;
  LevelData level_;
  ClimateData climate_;
  float xZero_ = 0, yZero_ = 0, rawX_ = NAN, rawY_ = NAN;
  // Eingelernte Einbaulage, als drei Einheitsvektoren im Sensorsystem.
  // rechts_ ist das Kreuzprodukt und wird nicht gespeichert, sondern
  // berechnet - so kann es gar nicht erst zu den anderen beiden passen.
  // Vorgaben, solange nichts eingelernt ist: vorn = +X, oben = +Z,
  // rechts = vorn x oben. Damit rechnet es auch ohne Einlernung sinnvoll.
  float oben_[3]{0, 0, 1}, vorn_[3]{1, 0, 0}, rechts_[3]{0, -1, 0};
  // Nullpunkt als neue Bezugslage (siehe LageRechnung.h): gespeichert wird nur
  // die Senkrechte; die Laengsrichtung kommt aus der Einlernung. obenN_/vornN_/
  // rechtsN_ sind die daraus abgeleiteten Achsen, mit denen gerechnet wird.
  // Ohne Nullpunkt sind sie gleich den eingelernten Achsen.
  float nullOben_[3]{0, 0, 1};
  bool nullAktiv_ = false;
  float obenN_[3]{0, 0, 1}, vornN_[3]{1, 0, 0}, rechtsN_[3]{0, -1, 0};
  float gRuhig_[3]{0, 0, -1};
  bool gRuhigOk_ = false;
  void bezugBerechnen();
  level_learning::GravityWindow gravityWindow_;
  level_learning::SmoothedGravity levelFilter_;
  level_learning::Learner learner_;
  bool gelernt_ = false;
  float lernGrad_ = 0;
  uint16_t lernRevision_ = 0;
  uint8_t lernStatus_ = 0;
  float lernBewegungGrad_ = 0;
  float lernMinimumGrad_ = 0;
  void lernErgebnis(uint8_t status) { lernStatus_ = status; ++lernRevision_; }
  void achsenUebernehmen(const level_learning::Axes& axes, float beleg);
  bool schwerkraft(float v[3]);   // fusionierter Vektor, beide Bausteine
  void achsenSpeichern();
  void achsenLaden();
  float lengthMm_ = config::level::VEHICLE_LENGTH_MM;
  float widthMm_ = config::level::VEHICLE_WIDTH_MM;
  uint32_t lastLevelSample_ = 0, lastBmeSample_ = 0;
  // Zeitpunkt des letzten frischen Messwerts vom Lagesensor (siehe tick()).
  uint32_t lastGravityMs_ = 0;
  static constexpr uint32_t kLevelStummMs = 5000;
  // Wiederanlauf: nach fehlgeschlagener Initialisierung oder unplausiblen
  // Messwerten wurde der Sensor frueher nie wieder angefasst - ein erst spaeter
  // angestecktes Geraet blieb bis zum Neustart tot. Jetzt erneute Versuche mit
  // wachsendem Abstand (kein enges Retry, das den I2C-Bus belastet).
  uint32_t levelRetryAt_ = 0, bmeRetryAt_ = 0;
  uint8_t levelFails_ = 0, bmeFails_ = 0;
  static uint32_t backoffMs(uint8_t fails);
  void busAbsuchen();     // meldet beim Start, was auf dem I2C-Bus antwortet
  void tryInitLevel();
  bool bno08xStarten(uint8_t adresse);
  void tryInitBme();
  static uint8_t leseKennung(uint8_t adresse);
  static uint8_t leseRegister(uint8_t adresse, uint8_t reg);
};
