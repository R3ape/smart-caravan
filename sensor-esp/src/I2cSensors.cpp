#include "I2cSensors.h"

#include <Wire.h>
#include "BleLink.h"
#include "Config.h"

void I2cSensors::begin() {
  Wire.begin(config::pins::I2C_SDA, config::pins::I2C_SCL);
  // Der BNO08x dehnt beim Zuruecksetzen den Takt deutlich laenger, als die
  // Vorgabe des ESP32 (50 ms) zulaesst - dann bricht die Bibliothek beim
  // Start ab. 250 ms sind reichlich und bremsen im Normalbetrieb nichts,
  // weil sie nur im Fehlerfall ueberhaupt erreicht werden.
  Wire.setTimeOut(250);
  // Der BNO08x schickt nach dem Zuruecksetzen ein rund 270 Byte langes
  // Ankuendigungspaket. Der Puffer des ESP32 fasst von Haus aus 128 - die
  // Bibliothek muesste dann stueckeln, was hier offenbar nicht traegt.
  Wire.setBufferSize(512);
  preferences_.begin("level-zero", false);
  xZero_ = preferences_.getFloat("x", 0.0F);
  yZero_ = preferences_.getFloat("y", 0.0F);
  lengthMm_ = preferences_.getFloat("length", config::level::VEHICLE_LENGTH_MM);
  widthMm_ = preferences_.getFloat("width", config::level::VEHICLE_WIDTH_MM);
  achsenLaden();
  // Nullpunkt: nur die neue Form (Senkrechte) gilt. Ein alter Winkelversatz
  // ("x"/"y") gehoert zur frueheren Rechnung und wird nicht mehr abgezogen -
  // der Nullpunkt ist dann einmal neu zu setzen.
  float nullFeld[3];
  if (preferences_.getBytesLength("nullup") == sizeof(nullFeld)) {
    preferences_.getBytes("nullup", nullFeld, sizeof(nullFeld));
    for (int i = 0; i < 3; ++i) nullOben_[i] = nullFeld[i];
    nullAktiv_ = true;
  }
  if (!nullAktiv_) xZero_ = yZero_ = 0;
  bezugBerechnen();

  busAbsuchen();
  tryInitLevel();
  tryInitBme();
}

// Den ganzen I2C-Bus absuchen und melden, was antwortet. Ohne das steht man bei
// einem Verdrahtungsfehler vor lauter Fehlschlaegen, ohne zu wissen, ob ueberhaupt
// jemand da ist - "BNO055 not found" und "Klimasensor nicht gefunden" sehen gleich
// aus, egal ob ein Baustein fehlt oder der ganze Bus tot ist.
void I2cSensors::busAbsuchen() {
  uint8_t gefunden = 0;
  Serial.print("I2C-Bus (SDA ");
  Serial.print(config::pins::I2C_SDA);
  Serial.print(", SCL ");
  Serial.print(config::pins::I2C_SCL);
  Serial.println("):");
  for (uint8_t adr = 0x08; adr < 0x78; ++adr) {
    Wire.beginTransmission(adr);
    if (Wire.endTransmission() != 0) continue;
    ++gefunden;
    // Nicht bei der Adresse stehenbleiben, sondern den Baustein selbst fragen:
    // Register 0x00 traegt beim BNO055 die Kennung 0xA0, Register 0xD0 beim
    // BME280 0x60 bzw. BMP280 0x58. Eine unerwartete Adresse allein sagt nicht,
    // WAS dort sitzt - und danach richtet sich, ob es ueberhaupt brauchbar ist.
    // ACHTUNG: den BNO08x NICHT mit Registerabfragen ansprechen. Er kennt keine
    // Register, sondern das paketbasierte SHTP - eine Registerabfrage schickt
    // ihm Unsinn und bringt ihn aus dem Tritt, sodass die Bibliothek danach
    // nicht mehr startet. Bei ihm genuegt die Adresse zur Erkennung.
    if (adr == 0x4A || adr == 0x4B) {
      Serial.printf("  0x%02X antwortet - BNO08x (Wasserwaage, SHTP)\n", adr);
      continue;
    }
    const uint8_t reg00 = leseRegister(adr, 0x00);
    const uint8_t regD0 = leseRegister(adr, 0xD0);
    const char* wer = reg00 == 0xA0   ? "BNO055 (Wasserwaage)"
                      : regD0 == 0x60 ? "BME280 (mit Luftfeuchte)"
                      : regD0 == 0x58 ? "BMP280 (ohne Luftfeuchte)"
                                      : "unbekannt";
    Serial.printf("  0x%02X antwortet - %s (Kennung 0x%02X)\n", adr, wer,
                  reg00 == 0xA0 ? reg00 : regD0);
  }
  if (!gefunden)
    Serial.println("  NICHTS antwortet. Entweder haengt kein Baustein am Bus, oder "
                   "SDA/SCL sind vertauscht, oder ein Geraet zieht den Bus fest.");
}

// 5, 10, 20, 40, 60 s - schnell genug fuer "spaeter angesteckt", langsam genug,
// dass ein fehlendes Geraet den Bus nicht dauerbelastet.
uint32_t I2cSensors::backoffMs(uint8_t fails) {
  const uint32_t ms = 5000u << (fails > 4 ? 4 : (fails ? fails - 1 : 0));
  return ms > 60000u ? 60000u : ms;
}

// Welcher Lagesensor haengt am Bus? Nicht raten, sondern nachsehen:
//  * BNO055  - Adresse 0x28/0x29, Register 0x00 traegt die Kennung 0xA0.
//  * BNO08x  - Adresse 0x4A/0x4B, kennt gar keine Register (SHTP).
// Module mit dem Aufdruck "GY-BNO055" tragen haeufig den BNO08x. Das faellt
// sonst nicht auf: die BNO055-Bibliothek findet an 0x28 nichts und meldet
// schlicht "not found", waehrend der Baustein an 0x4A froehlich antwortet.
void I2cSensors::tryInitLevel() {
  if (!config::level::ENABLED) { levelStatus.fail("disabled"); return; }

  for (uint8_t adr : {(uint8_t)0x28, (uint8_t)0x29}) {
    if (leseRegister(adr, 0x00) != 0xA0) continue;
    bno_ = Adafruit_BNO055(55, adr);
    // Eine stationaere Wasserwaage braucht nur die Beschleunigung der Erde.
    // Im NDOF-Fusionsmodus kann eine neue Gyro-/Magnetometer-Kalibrierung
    // den berechneten Gravity-Vektor bei stehendem Fahrzeug verschieben.
    if (!bno_.begin(OPERATION_MODE_ACCONLY)) continue;
    lageTyp_ = LageTyp::Bno055;
    Serial.printf("Lagesensor an 0x%02X: BNO055 (Beschleunigung, ohne Fusion)\n", adr);
    levelStatus.success();
    levelFails_ = 0; levelRetryAt_ = 0;
    lastGravityMs_ = millis();
    return;
  }

  for (uint8_t adr : {(uint8_t)0x4A, (uint8_t)0x4B}) {
    Wire.beginTransmission(adr);
    if (Wire.endTransmission() != 0) continue;
    if (!bno08xStarten(adr)) {
      Serial.printf("Lagesensor an 0x%02X antwortet, laesst sich aber nicht starten\n", adr);
      continue;
    }
    lageTyp_ = LageTyp::Bno08x;
    Serial.printf("Lagesensor an 0x%02X: BNO08x (SHTP)\n", adr);
    levelStatus.success();
    levelFails_ = 0; levelRetryAt_ = 0;
    lastGravityMs_ = millis();
    return;
  }

  lageTyp_ = LageTyp::Keiner;
  if (levelFails_ < 5) ++levelFails_;
  levelRetryAt_ = millis() + backoffMs(levelFails_);
  levelStatus.fail("Lagesensor nicht gefunden");
}

// Der BNO08x liefert nicht von sich aus - man muss den gewuenschten Bericht
// ausdruecklich bestellen. Der Drehvektor enthaelt die fertige Fusionsloesung
// als Quaternion; daraus ergeben sich Nick- und Rollwinkel unmittelbar.
bool I2cSensors::bno08xStarten(uint8_t adresse) {
  // Zwei Anlaeufe: der erste kann fehlschlagen, wenn der Baustein noch mit
  // seinem Hochlauf beschaeftigt ist.
  for (uint8_t versuch = 0; versuch < 2; ++versuch) {
    if (bno08x_.begin(adresse, Wire)) {
      // Drehvektor alle 50 ms - dichter als unser Abtasttakt, damit immer ein
      // frischer Wert bereitliegt.
      // NUR die Schwerkraft: daraus ergeben sich Nick- und Rollwinkel
      // unmittelbar, und sie ist zugleich die Grundlage des Einlernens. Ein
      // zweiter Bericht braechte nichts und wuerde nur den Kanal teilen.
      bno08x_.enableGravity(50);
      return true;
    }
    delay(300);
  }
  return false;
}

// Ein beliebiges Register lesen. 0 bedeutet: nichts geantwortet.
uint8_t I2cSensors::leseRegister(uint8_t adresse, uint8_t reg) {
  Wire.beginTransmission(adresse);
  Wire.write(reg);
  if (Wire.endTransmission() != 0) return 0;
  if (Wire.requestFrom(adresse, (uint8_t)1) != 1) return 0;
  return Wire.read();
}

// Register 0xD0 traegt die Bausteinkennung. 0 bedeutet: nichts geantwortet.
uint8_t I2cSensors::leseKennung(uint8_t adresse) {
  Wire.beginTransmission(adresse);
  Wire.write(0xD0);
  if (Wire.endTransmission() != 0) return 0;
  if (Wire.requestFrom(adresse, (uint8_t)1) != 1) return 0;
  return Wire.read();
}

// Erst nachsehen, WAS am Bus haengt, dann den passenden Treiber starten.
// Vorher wurde blind Adafruit_BME280 genommen; die Bibliothek prueft die
// Kennung und lehnt einen BMP280 ab - der Sensor blieb dann komplett stumm,
// auch fuer die Temperatur, die der BMP280 durchaus liefert. HW-611-Module
// werden als BME280 verkauft, tragen aber meist einen BMP280.
void I2cSensors::tryInitBme() {
  if (!config::climate::BME280_ENABLED) { bmeStatus.fail("disabled"); return; }
  const uint8_t adressen[2] = {config::climate::BME280_I2C_ADDRESS,
                               config::climate::BME280_I2C_ADDRESS == 0x76 ? (uint8_t)0x77
                                                                           : (uint8_t)0x76};
  for (uint8_t adresse : adressen) {
    const uint8_t kennung = leseKennung(adresse);
    if (kennung == 0x60) {                       // BME280, mit Luftfeuchte
      if (!bme_.begin(adresse)) continue;
      bme_.setSampling(Adafruit_BME280::MODE_FORCED,
                       Adafruit_BME280::SAMPLING_X2,   // Temperatur
                       Adafruit_BME280::SAMPLING_X4,   // Druck
                       Adafruit_BME280::SAMPLING_X1,   // Feuchte
                       Adafruit_BME280::FILTER_OFF);
      istBme_ = true;
    } else if (kennung == 0x58 || kennung == 0x56 || kennung == 0x57) {  // BMP280
      if (!bmp_.begin(adresse)) continue;
      bmp_.setSampling(Adafruit_BMP280::MODE_FORCED,
                       Adafruit_BMP280::SAMPLING_X2,
                       Adafruit_BMP280::SAMPLING_X4,
                       Adafruit_BMP280::FILTER_OFF);
      istBme_ = false;
    } else {
      continue;
    }
    bmeAdresse_ = adresse;
    Serial.printf("Klimasensor an 0x%02X: %s (Kennung 0x%02X)\n", adresse,
                  istBme_ ? "BME280 mit Luftfeuchte" : "BMP280 OHNE Luftfeuchte", kennung);
    bmeStatus.success();
    bmeFails_ = 0; bmeRetryAt_ = 0;
    return;
  }
  // Nichts Passendes gefunden - melden, WAS statt dessen antwortet. "Nicht
  // gefunden" allein laesst offen, ob die Adresse oder der Baustein falsch ist.
  for (uint8_t adresse : adressen) {
    const uint8_t kennung = leseKennung(adresse);
    if (kennung) Serial.printf("I2C 0x%02X: unbekannte Bausteinkennung 0x%02X\n", adresse, kennung);
  }
  if (bmeFails_ < 5) ++bmeFails_;
  bmeRetryAt_ = millis() + backoffMs(bmeFails_);
  bmeStatus.fail("Klimasensor nicht gefunden");
}

void I2cSensors::tick() {
  const uint32_t now = millis();
  // Faellige Wiederanlaufversuche zuerst.
  if (!levelStatus.online && levelRetryAt_ && static_cast<int32_t>(now - levelRetryAt_) >= 0) tryInitLevel();
  if (!bmeStatus.online && bmeRetryAt_ && static_cast<int32_t>(now - bmeRetryAt_) >= 0) tryInitBme();
  if (levelStatus.online && now - lastLevelSample_ >= config::level::SAMPLE_MS) {
    lastLevelSample_ = now;
    // EIN Rechenweg fuer beide Bausteine und fuer gelernt wie ungelernt: aus
    // dem Schwerkraftvektor und den drei Achsen. Ungelernt gelten die Vorgaben
    // (vorn = +X, oben = +Z); nach dem Einlernen die gemessenen.
    float g[3];
    float rollGrad = NAN, nickGrad = NAN;
    const bool frisch = schwerkraft(g);
    if (frisch) lastGravityMs_ = now;
    // Bleiben die Messwerte aus, stand frueher der letzte Wert fuer immer da und der Sensor
    // galt weiter als in Ordnung (am Geraet: "Neigung ueber 45 Grad" trotz Zurueckstellen).
    if (!frisch && now - lastGravityMs_ >= kLevelStummMs) {
      Serial.println("Lagesensor liefert keine Werte mehr - wird neu gestartet");
      level_.rawRollDegrees = level_.rawPitchDegrees = NAN;
      level_.rollDegrees = level_.pitchDegrees = NAN;
      level_.rollMm = level_.pitchMm = NAN;
      rawX_ = rawY_ = NAN;
      gRuhigOk_ = false;
      levelFilter_ = {};          // nicht mit der alten Lage mischen
      levelStatus.fail("Lagesensor liefert keine Werte");
      levelRetryAt_ = now + 1000;
    }
    if (frisch) {
      gravityWindow_.push(g, now);
      if (learner_.hasReference()) {
        level_learning::Snapshot probe;
        if (gravityWindow_.snapshot(now, probe) == level_learning::SampleResult::Ready)
          lernBewegungGrad_ = learner_.motion(probe, lernMinimumGrad_);
      }
      const float* ruhig = levelFilter_.push(g);
      for (int i = 0; i < 3; ++i) gRuhig_[i] = ruhig[i];
      gRuhigOk_ = true;
      // Zwei Winkelpaare aus demselben Vektor: roh (eingelernte Achsen) und mit
      // Nullpunkt (neue Bezugslage). Ohne Nullpunkt sind beide gleich.
      // Vorn angehoben -> Schwerkraft kippt nach vorn -> positiver Nickwinkel.
      float rollRoh, nickRoh;
      if (lagerechnung::winkel(ruhig, vorn_, rechts_, oben_, rollRoh, nickRoh)) {
        rawX_ = rollRoh; rawY_ = nickRoh;
      } else {
        rawX_ = rawY_ = NAN;
      }
      if (!lagerechnung::winkel(ruhig, vornN_, rechtsN_, obenN_, rollGrad, nickGrad))
        rollGrad = nickGrad = NAN;
    }
    // NICHT "return": das verliesse tick() ganz und uebersprunge den
    // Klimasensor weiter unten gleich mit.
    if (frisch && isfinite(rawX_) && isfinite(rawY_) && isfinite(rollGrad) && isfinite(nickGrad)) {
      level_.rawRollDegrees = rawX_;
      level_.rawPitchDegrees = rawY_;
      level_.rollDegrees = rollGrad;
      level_.pitchDegrees = nickGrad;
      level_.rollMm = tanf(level_.rollDegrees * DEG_TO_RAD) * widthMm_;
      level_.pitchMm = tanf(level_.pitchDegrees * DEG_TO_RAD) * lengthMm_;
      levelStatus.success();
    } else if (frisch) {
      // Nur bei einem WIRKLICH gelesenen, aber unplausiblen Wert Alarm geben.
      // Ein ausbleibender Bericht ist normal und darf den Sensor nicht als
      // defekt melden.
      levelStatus.fail("unplausibler Wert vom Lagesensor");
      if (levelFails_ < 5) ++levelFails_;
      levelRetryAt_ = now + backoffMs(levelFails_);
    }
  }
  if (bmeStatus.online && now - lastBmeSample_ >= config::climate::BME280_SAMPLE_MS) {
    lastBmeSample_ = now;
    // EINZELMESSBETRIEB statt Dauerlauf. Die Bibliotheken stellen von sich aus
    // MODE_NORMAL mit 16-facher Ueberabtastung und 1 ms Pause ein - der
    // Baustein misst also ununterbrochen und erwaermt sich dabei selbst;
    // Bosch warnt im Datenblatt ausdruecklich davor und empfiehlt fuer eine
    // genaue Temperatur den Einzelmessbetrieb. Wir lesen ohnehin nur alle
    // 3 s, der Dauerlauf war also reine Verschwendung. Am Geraet fiel es auf,
    // weil der Baustein rund 1 Grad ueber den beiden DS18B20 lag.
    if (istBme_) bme_.takeForcedMeasurement(); else bmp_.takeForcedMeasurement();
    climate_.inside   = istBme_ ? bme_.readTemperature() : bmp_.readTemperature();
    climate_.pressure = (istBme_ ? bme_.readPressure() : bmp_.readPressure()) / 100.0F;
    // Beim BMP280 bleibt die Feuchte bewusst NAN - der Baustein hat schlicht
    // keinen Feuchtefuehler. NAN ist die ehrliche Angabe "nicht vorhanden";
    // eine 0 waere ein Messwert und damit gelogen. Die Gueltigkeitspruefung
    // darf sie deshalb nicht verlangen, sonst gaelte der Sensor als defekt.
    climate_.humidity = istBme_ ? bme_.readHumidity() : NAN;
    if (isfinite(climate_.inside) && (!istBme_ || isfinite(climate_.humidity))) {
      bmeStatus.success(); bmeFails_ = 0;
    } else {
      bmeStatus.fail("unplausibler Messwert vom Klimasensor");
      if (bmeFails_ < 5) ++bmeFails_;
      bmeRetryAt_ = now + backoffMs(bmeFails_);
    }
  }
}

// Schwerkraftrichtung im Sensorsystem. Beim BNO055 aus dem Beschleunigungssensor
// (ohne Gyro-/Magnetometer-Fusion), beim BNO08x aus dem Gravity-Bericht.
// Der BNO055-Rohwert wird fuer die Anzeige in levelFilter_ geglaettet.
bool I2cSensors::schwerkraft(float v[3]) {
  if (lageTyp_ == LageTyp::Bno08x) {
    // ZWINGEND: die Bibliothek liefert zwischengespeicherte Werte, die
    // ausschliesslich hier aufgefrischt werden. Ohne diesen Aufruf stehen die
    // Zahlen still, waehrend der Sensor weiter als online gilt - genau dieser
    // Fehler war am Geraet zu sehen.
    // Hat sich der Baustein selbst zurueckgesetzt, ist die Bestellung des Berichts weg.
    if (bno08x_.hasReset()) bno08x_.enableGravity(50);
    if (!bno08x_.dataAvailable()) return false;
    v[0] = bno08x_.getGravityX();
    v[1] = bno08x_.getGravityY();
    v[2] = bno08x_.getGravityZ();
  } else if (lageTyp_ == LageTyp::Bno055) {
    const imu::Vector<3> g = bno_.getVector(Adafruit_BNO055::VECTOR_ACCELEROMETER);
    v[0] = g.x(); v[1] = g.y(); v[2] = g.z();
  } else {
    return false;
  }
  const float betrag = sqrtf(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
  if (!isfinite(betrag) || betrag < 1.0F) return false;   // unplausibel
  v[0] /= betrag; v[1] /= betrag; v[2] /= betrag;
  return true;
}

// Schritt 1: Eine ruhende Referenz liefert OBEN. Die bisher aktive Lage bleibt
// unveraendert, bis Schritt 2 erfolgreich war.
bool I2cSensors::lernWaagerecht() {
  level_learning::Snapshot sample;
  const auto result = gravityWindow_.snapshot(millis(), sample);
  if (result != level_learning::SampleResult::Ready) {
    learner_.clearReference();
    lernBewegungGrad_ = lernMinimumGrad_ = 0;
    lernErgebnis(result == level_learning::SampleResult::Unstable
                    ? LEVEL_LEARN_UNSTABLE : LEVEL_LEARN_NO_SENSOR);
    return false;
  }
  learner_.reference(sample);
  lernBewegungGrad_ = 0;
  lernMinimumGrad_ = 0.30F;
  lernErgebnis(LEVEL_LEARN_REFERENCE_READY);
  Serial.printf("Einbaulage Referenz: g=(%.3f %.3f %.3f), Rauschen %.2f Grad\n",
                sample.gravity[0], sample.gravity[1], sample.gravity[2], sample.noiseDeg);
  return true;
}

// Schritt 2: Die gemittelte Schwerkraftaenderung zeigt nach vorn. Die benoetigte
// Bewegung wird aus dem gemessenen Rauschen bestimmt, mit 0,3 Grad Untergrenze.
float I2cSensors::lernVorn() {
  if (!learner_.hasReference()) { lernErgebnis(LEVEL_LEARN_NO_REFERENCE); return 0; }
  level_learning::Snapshot sample;
  const auto result = gravityWindow_.snapshot(millis(), sample);
  if (result != level_learning::SampleResult::Ready) {
    lernErgebnis(result == level_learning::SampleResult::Unstable
                    ? LEVEL_LEARN_UNSTABLE : LEVEL_LEARN_NO_SENSOR);
    return 0;
  }
  level_learning::Axes candidate;
  float grad = 0;
  if (!learner_.fromMotion(sample, candidate, grad, lernMinimumGrad_)) {
    lernBewegungGrad_ = grad;
    lernErgebnis(LEVEL_LEARN_TOO_SMALL);
    Serial.printf("Einbaulage: %.2f Grad, benoetigt %.2f Grad\n",
                  grad, lernMinimumGrad_);
    return 0;
  }
  lernBewegungGrad_ = grad;
  achsenUebernehmen(candidate, grad);
  lernErgebnis(LEVEL_LEARN_AUTO_OK);
  Serial.printf("Einbaulage gelernt (%.1f Grad): vorn = (%.3f %.3f %.3f)\n",
                grad, vorn_[0], vorn_[1], vorn_[2]);
  return grad;
}

bool I2cSensors::lernManuell(uint8_t achse) {
  if (!learner_.hasReference()) { lernErgebnis(LEVEL_LEARN_NO_REFERENCE); return false; }
  level_learning::Axes candidate;
  if (!learner_.fromAxis(achse, candidate)) {
    lernErgebnis(LEVEL_LEARN_BAD_AXIS);
    return false;
  }
  achsenUebernehmen(candidate, -1.0F - achse);
  lernErgebnis(LEVEL_LEARN_MANUAL_OK);
  Serial.printf("Einbaulage manuell: Sensorachse %u zeigt nach vorn\n", achse);
  return true;
}

bool I2cSensors::lernRichtungenUmkehren() {
  if (!gelernt_) {
    lernErgebnis(LEVEL_LEARN_NOT_LEARNED);
    return false;
  }
  level_learning::Axes candidate;
  for (int i = 0; i < 3; ++i) {
    candidate.up[i] = oben_[i];
    candidate.front[i] = vorn_[i];
    candidate.right[i] = rechts_[i];
  }
  level_learning::invertHorizontal(candidate);
  achsenUebernehmen(candidate, lernGrad_);
  learner_.clearReference();
  lernErgebnis(LEVEL_LEARN_INVERT_OK);
  Serial.println("Einbaulage: beide Richtungen umgekehrt; Nullpunkt geloescht");
  return true;
}

void I2cSensors::achsenUebernehmen(const level_learning::Axes& axes, float beleg) {
  for (int i = 0; i < 3; ++i) {
    oben_[i] = axes.up[i]; vorn_[i] = axes.front[i]; rechts_[i] = axes.right[i];
  }
  gelernt_ = true;
  lernGrad_ = beleg;
  // Ein alter Nullpunkt gehoert zu den alten Achsen und darf nicht weiter gelten.
  xZero_ = yZero_ = 0;
  preferences_.putFloat("x", xZero_);
  preferences_.putFloat("y", yZero_);
  nullAktiv_ = false;
  preferences_.remove("nullup");
  bezugBerechnen();
  achsenSpeichern();
}

// Achsen fuer die Winkelrechnung: mit Nullpunkt die neue Bezugslage, sonst die
// eingelernten bzw. vorgegebenen Achsen.
void I2cSensors::bezugBerechnen() {
  if (nullAktiv_) {
    float o[3] = {nullOben_[0], nullOben_[1], nullOben_[2]};
    float v[3] = {vorn_[0], vorn_[1], vorn_[2]};
    float r[3];
    if (lagerechnung::dreibein(o, v, r)) {
      for (int i = 0; i < 3; ++i) { obenN_[i] = o[i]; vornN_[i] = v[i]; rechtsN_[i] = r[i]; }
      return;
    }
    nullAktiv_ = false;   // unbrauchbar (Laengsrichtung parallel zur Senkrechten)
  }
  for (int i = 0; i < 3; ++i) { obenN_[i] = oben_[i]; vornN_[i] = vorn_[i]; rechtsN_[i] = rechts_[i]; }
}

void I2cSensors::achsenSpeichern() {
  // Der gemessene Winkel gehoert MIT in den Speicher: er ist der Beleg, den das
  // Display auswertet. Ohne ihn saehe eine geladene Einlernung nach einem
  // Neustart wie "nie eingelernt" aus.
  float feld[7] = {oben_[0], oben_[1], oben_[2], vorn_[0], vorn_[1], vorn_[2], lernGrad_};
  preferences_.putBytes("achsen", feld, sizeof(feld));
}

void I2cSensors::achsenLaden() {
  float feld[7];
  if (preferences_.getBytesLength("achsen") != sizeof(feld)) return;
  preferences_.getBytes("achsen", feld, sizeof(feld));
  for (uint8_t i = 0; i < 3; ++i) { oben_[i] = feld[i]; vorn_[i] = feld[3+i]; }
  lernGrad_ = feld[6];
  rechts_[0] = vorn_[1]*oben_[2] - vorn_[2]*oben_[1];
  rechts_[1] = vorn_[2]*oben_[0] - vorn_[0]*oben_[2];
  rechts_[2] = vorn_[0]*oben_[1] - vorn_[1]*oben_[0];
  gelernt_ = true;
  Serial.println("Einbaulage aus dem Speicher uebernommen");
}

void I2cSensors::zeroLevel() {
  if (!gRuhigOk_ || !isfinite(rawX_) || !isfinite(rawY_)) return;
  // Neue Bezugslage aus der beruhigten Schwerkraft; die Laengsrichtung bleibt
  // die eingelernte. Scheitert das (Sensor um 90 Grad gekippt), bleibt der
  // bisherige Nullpunkt bestehen, statt halb umgestellt zu werden.
  float o[3], v[3], r[3];
  if (!lagerechnung::nullpunkt(gRuhig_, vorn_, o, v, r)) return;
  for (int i = 0; i < 3; ++i) nullOben_[i] = o[i];
  nullAktiv_ = true;
  // Nur zur Anzeige/Diagnose: die rohen Winkel in der Nullpunkt-Lage.
  xZero_ = rawX_;
  yZero_ = rawY_;
  preferences_.putFloat("x", xZero_);
  preferences_.putFloat("y", yZero_);
  preferences_.putBytes("nullup", nullOben_, sizeof(nullOben_));
  bezugBerechnen();
  level_.rollDegrees = 0;
  level_.pitchDegrees = 0;
  level_.rollMm = 0;
  level_.pitchMm = 0;
}

bool I2cSensors::dimensionsValid(float lengthMm, float widthMm) {
  return isfinite(lengthMm) && isfinite(widthMm) &&
         lengthMm >= 1000 && lengthMm <= 20000 && widthMm >= 1000 && widthMm <= 4000;
}

bool I2cSensors::setDimensions(float lengthMm, float widthMm) {
  if (!dimensionsValid(lengthMm, widthMm)) return false;
  lengthMm_ = lengthMm;
  widthMm_ = widthMm;
  preferences_.putFloat("length", lengthMm_);
  preferences_.putFloat("width", widthMm_);
  return true;
}
