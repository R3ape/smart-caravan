#pragma once

#include <lvgl.h>
#include "GasVerbrauch.h"
#include "Telemetry.h"
#include "SystemStatus.h"  // Module/kModuleCount fuer das Status-Center

// Display-Oberflaeche im Stil der Knaus-Demo (1024x600, native LVGL,
// render-guenstig: flache Panels, kein Blur/Schatten/Dauer-Animation).
// Einzige aktive UI; wird von main.cpp direkt instanziiert. begin(Telemetry)/
// update(Telemetry)/setSdOnline() bilden die oeffentliche Schnittstelle.
class KnausUi {
 public:
  void begin();
  void update(const Telemetry& telemetry);
  void updateOta();   // Funkupdate-Vollbild nachfuehren (selbst gedrosselt, billig)
  void setSdOnline(bool online);

 private:
  enum Page : uint8_t { HOME, LEVEL, WATER, ENERGY, HISTORY, SETTINGS, PAGE_COUNT };

  // --- Chrome ---
  lv_obj_t* pages_[PAGE_COUNT]{};
  lv_obj_t* navBtns_[PAGE_COUNT]{};
  lv_obj_t* navIcons_[PAGE_COUNT]{};
  lv_obj_t* navLabels_[PAGE_COUNT]{};
  lv_obj_t* navMarkers_[PAGE_COUNT]{};
  lv_obj_t* pageTitle_ = nullptr;
  lv_obj_t* pageSubtitle_ = nullptr;
  lv_obj_t* clock_ = nullptr;
  lv_obj_t* date_ = nullptr;
  uint8_t sysSchwere_ = 0;          // Severity aus dem Systemstatus
  lv_obj_t* homeStatusFirst_ = nullptr;
  lv_obj_t* homeStatusSecond_ = nullptr;
  lv_obj_t* homeStatusDot_ = nullptr;
  lv_obj_t* homeFooter_ = nullptr;
  lv_obj_t* dotAp_ = nullptr;
  lv_obj_t* dotWlan_ = nullptr;
  lv_obj_t* dotBle_ = nullptr;
  lv_obj_t* dotSd_ = nullptr;
  Page active_ = HOME;
  bool sdOnline_ = false;

  // --- Uebersicht Live-Labels ---
  lv_obj_t* coInside_ = nullptr;
  lv_obj_t* coHoehe_ = nullptr;      // "Hoehe ca. x m" oben rechts auf der Klima-Karte
  uint32_t hoeheLesenAm_ = 0;
  lv_obj_t* coInsideRh_ = nullptr;   // Luftfeuchte unter Innen 1 auf der Klima-Karte
  lv_obj_t* climBoxRh_ = nullptr;    // Feuchte je Innensensor in der Klima-Uebersicht
  lv_obj_t* climDispRh_ = nullptr;
  lv_obj_t* coAwning_ = nullptr;
  lv_obj_t* coOutside_ = nullptr;
  lv_obj_t* coWater_ = nullptr;
  lv_obj_t* fwLiters_ = nullptr;
  lv_obj_t* fwPct_ = nullptr;
  lv_obj_t* fwBar_ = nullptr;
  lv_obj_t* fwRange_ = nullptr;
  lv_obj_t* gasKg_ = nullptr;
  lv_obj_t* gasPct_ = nullptr;
  lv_obj_t* gasBar_ = nullptr;
  lv_obj_t* miniLR_ = nullptr;
  lv_obj_t* miniFB_ = nullptr;
  lv_obj_t* miniStatus_ = nullptr;
  lv_obj_t* miniHeadline_ = nullptr;
  lv_obj_t* miniAdvice_ = nullptr;
  lv_obj_t* miniBubble_ = nullptr;
  lv_obj_t* bmsSoc_ = nullptr;
  lv_obj_t* bmsV_ = nullptr;
  lv_obj_t* bmsA_ = nullptr;
  lv_obj_t* bmsW_ = nullptr;
  lv_obj_t* bmsRuntime_ = nullptr;   // Restlaufzeit/Ladezeit (Uebersicht)
  lv_obj_t* bmsRuntimeCaption_ = nullptr;
  lv_obj_t* eBmsRuntime_ = nullptr;  // Restlaufzeit/Ladezeit (Energie-Seite)
  float battAEma_ = 1e9f;            // geglaetteter Batteriestrom (EMA); 1e9 = uninitialisiert
  lv_obj_t* solW_ = nullptr;
  lv_obj_t* solA_ = nullptr;
  lv_obj_t* solState_ = nullptr;
  lv_obj_t* shoreW_ = nullptr;
  lv_obj_t* shoreA_ = nullptr;
  lv_obj_t* shoreV_ = nullptr;
  lv_obj_t* shoreCost_ = nullptr;
  lv_obj_t* shoreCostLbl_ = nullptr;   // Beschriftung: 'heute' vs. 'seit Start'

  // --- Detailseiten Live-Labels ---
  lv_obj_t* wTankFill_ = nullptr;
  lv_obj_t* wLiters_ = nullptr;
  lv_obj_t* wPct_ = nullptr;
  lv_obj_t* wRange_ = nullptr;
  lv_obj_t* bigBubble_ = nullptr;
  lv_obj_t* bigLR_ = nullptr;
  lv_obj_t* bigFB_ = nullptr;
  lv_obj_t* lvlStatus_ = nullptr;
  lv_obj_t* eBmsSoc_ = nullptr;
  lv_obj_t* eBmsV_ = nullptr;
  lv_obj_t* eBmsA_ = nullptr;
  lv_obj_t* eBmsW_ = nullptr;
  lv_obj_t* eSolW_ = nullptr;
  lv_obj_t* eSolPhase_ = nullptr;   // Ladephase des Victron-Reglers
  lv_obj_t* eSolA_ = nullptr;
  lv_obj_t* eShoreW_ = nullptr;
  lv_obj_t* eShoreV_ = nullptr;
  lv_obj_t* eShoreA_ = nullptr;
  lv_obj_t* eShoreCost_ = nullptr;
  lv_obj_t* wCalCap_ = nullptr;
  lv_obj_t* wCalDist_ = nullptr;
  lv_obj_t* wConsumedToday_ = nullptr;   // "Seit 00:00" (echt: Pegel-Rueckgang)
  lv_obj_t* wRangeCell_ = nullptr;       // Reichweite-Zelle (konsistent mit Tankseite)
  float waterMidnightL_ = -1.0f;         // Tages-Basispegel (<0 = ungesetzt)
  int waterBaselineYday_ = -1;           // Tag der Basis (Reset bei Tageswechsel/Nachfuellen)
  lv_obj_t* autoDimSwitch_ = nullptr;
  bool autoDimOn_ = false;
  lv_obj_t* brightnessSlider_ = nullptr;
  lv_obj_t* demoSwitch_ = nullptr;
  bool demoOn_ = false;
  // Automatisch abdunkeln: Nacht-Zeitfenster (Minuten seit Mitternacht) + Nacht-
  // Helligkeit. Ausserhalb des Fensters gilt brightnessPct_ (Slider), innerhalb
  // dimNightPct_. autoDimActive_ merkt den Zustand -> Backlight nur bei Wechsel neu.
  int brightnessPct_ = 80;       // aktuelle Tages-/Slider-Helligkeit
  bool autoDimActive_ = false;   // aktuell im Nachtfenster?
  // Setzt der Bediener Zeitfenster oder Schalter, muss die Helligkeit auch dann
  // neu angewandt werden, wenn sich der berechnete Zustand nicht aendert.
  bool dimErzwingen_ = false;
  int dimStartMin_ = 22 * 60;
  int dimEndMin_ = 7 * 60;
  int dimNightPct_ = 20;
  uint32_t lastAutoDimMs_ = 0;   // Drosselung der Zeitpruefung
  lv_obj_t* dimStartDrop_ = nullptr;
  lv_obj_t* dimEndDrop_ = nullptr;
  lv_obj_t* dimNightDrop_ = nullptr;
  // Abdunkeln nach Sonnenstand (statt festem Zeitfenster): Ort und Vorlauf.
  bool dimSun_ = false;
  int dimOrt_ = 1, dimOff_ = 30;   // Index in sonnenstand::kOrte, Vorlauf in Minuten
  lv_obj_t* dimModeBtn_[2] = {nullptr, nullptr};   // Feste Zeiten | Sonnenstand
  lv_obj_t* dimFestObj_[4] = {nullptr, nullptr, nullptr, nullptr};   // nur im Zeitfenster-Modus
  lv_obj_t* dimSunObj_[4] = {nullptr, nullptr, nullptr, nullptr};   // nur im Sonnen-Modus
  lv_obj_t* dimOrtDrop_ = nullptr;
  lv_obj_t* dimOffDrop_ = nullptr;
  lv_obj_t* autoDimHint_ = nullptr;
  void reloadDimFromDevice();    // Regler neu aus dem Speicher laden, wenn Weboberflaeche oder Handy sie geaendert haben
  uint32_t dimGen_ = 0;          // zuletzt gesehener deviceDimGeneration()
  void showDimMode();            // Bedienelemente je nach Modus ein-/ausblenden und ausrichten
  void setDimHint(const char* text);
  void applyDim();               // effektive Helligkeit an das PWM-Backlight geben
  void applyAutoDim();
  void shellyScanTick();         // Ergebnis der Shelly-Hintergrundsuche melden
  bool shellyScanWar_ = false;   // lief beim letzten Takt eine Suche?
  // Einstellungen wie auf dem Handy: eine Einstiegsliste (setHub_), jede Zeile oeffnet
  // eine Unterseite (setCat_). setCatSel_ = -1 zeigt die Liste.
  static constexpr int kSetCats = 8;   // Helligkeit, Sprache, Sensoren, Zubehoer, WLAN, Energie, Geraet, Wartung
  static constexpr int kSetGeraet = 6; // Unterseite mit der Systemdiagnose
  lv_obj_t* setHub_ = nullptr;
  lv_obj_t* setCat_[kSetCats] = {};
  lv_obj_t* hubSt_[kSetCats] = {};     // Zustandstext rechts in jeder Zeile
  int setCatSel_ = -1;
  void showSettingsCat(int cat);
  void refreshHubStatus();
  static void onSettingsBack(lv_event_t* e);
  // System-Untermenue: echte Diagnose (Chip-Temp, RAM/PSRAM, SD, Sensor, FW).
  // Werte werden aus update() aufgefrischt, solange die System-Kategorie sichtbar ist.
  lv_obj_t* sysTemp_ = nullptr;
  lv_obj_t* sysCpu_ = nullptr;
  lv_obj_t* sysRam_ = nullptr;
  lv_obj_t* sysPsram_ = nullptr;
  lv_obj_t* sysUptime_ = nullptr;
  lv_obj_t* sysWifi_ = nullptr;
  lv_obj_t* sysSd_ = nullptr;
  lv_obj_t* sysSensorState_ = nullptr;
  lv_obj_t* sysSensorFw_ = nullptr;
  lv_obj_t* sysSensorRam_ = nullptr;
  lv_obj_t* sysDispFw_ = nullptr;
  uint32_t lastSysInfoMs_ = 0;
  void refreshSystemInfo();

  // BLE-Scan-Modal
  lv_obj_t* modal_ = nullptr;
  lv_obj_t* bleList_ = nullptr;
  lv_obj_t* bleStatus_ = nullptr;
  lv_obj_t* lernStatus_ = nullptr;
  lv_obj_t* lernAchse_ = nullptr;
  bool lernOpen_ = false;
  bool lernWartet_ = false;
  uint32_t lernWartetBis_ = 0;
  uint16_t lernRevisionVorher_ = 0;
  bool lernTimeout_ = false;
  lv_obj_t* feuchteBanner_ = nullptr;
  lv_obj_t* feuchteText_ = nullptr;
  lv_obj_t* feuchteTat_ = nullptr;
  uint8_t feuchteStufe_ = 0;        // feuchte::Stufe, als Zahl gehalten
  bool feuchteWeggeklappt_ = false;
  bool periphOpen_ = false;
  lv_obj_t* readerSensor_ = nullptr;   // Auswahl "Sensorbox liest" im Gassensor-Dialog
  lv_obj_t* readerDisplay_ = nullptr;  // Auswahl "Display liest"
  static void onReaderSensor(lv_event_t* e);
  static void onReaderDisplay(lv_event_t* e);
  static void leserWaehlen(KnausUi* s, uint8_t leser);
  uint8_t periphRole_ = 0;          // 0 = BMS, 1 = Victron
  uint32_t periphNextRefresh_ = 0;
  bool periphVerify_ = false;
  uint32_t periphVerifyAt_ = 0;
  lv_obj_t* periphVerifyLbl_ = nullptr;
  lv_obj_t* periphAcceptBtn_ = nullptr;
  bool romOpen_ = false;
  uint32_t romNextRefresh_ = 0;
  bool gasOpen_ = false;
  lv_obj_t* gasRawLbl_ = nullptr;
  lv_obj_t* gasRefTA_ = nullptr;
  bool gasWartet_ = false;        // Kalibrierung gesendet, Beleg steht aus
  uint32_t gasWartetBis_ = 0;
  float gasFaktorVorher_ = 0.0F;  // um eine ECHTE Aenderung zu erkennen
  bool bleScanning_ = false;
  bool bleScanSeen_ = false;
  uint32_t bleScanStart_ = 0;
  // Gas-Kalibrier-Dialog
  lv_obj_t* gasTA_ = nullptr;
  lv_obj_t* gas11_ = nullptr;
  lv_obj_t* gas5_ = nullptr;
  float gasSelCap_ = 11.0F;
  // Gasflasche auf der Seite Wasser & Gas
  lv_obj_t* gasPanel_ = nullptr;
  lv_obj_t* gasTile2_ = nullptr;
  // Uebersicht (neuer Look): eine Karte mit drei Formanzeigen
  lv_obj_t* heroTile_[3] = {};       // Batterie, Wasser, Gas (anklickbare Huelle)
  lv_obj_t* heroGrp_[3] = {};        // Inhalt der Kachel, wird in der Huelle zentriert
  lv_obj_t* waterPanel_ = nullptr;   // Frischwasser-Karte (Querformat)
  lv_obj_t* climDiv_[2] = {};        // Trennstriche der Klima-Karte (Querformat)
  int waterShift_ = 0;               // um so viel sind die Inhalte der Wasser-Karte nach rechts gerueckt
  void layoutClimate();
  void layoutWaterPage();
  // Neue Ansichten nach den Vorlagen: die alten Seiten laufen unsichtbar als Datenebene weiter,
  // die Anzeigen werden in die neuen Karten umgehaengt.
  void buildViewHome(lv_obj_t* page, bool pt);
  lv_obj_t* climRow_[4] = {};            // Zeilen der Klima-Tabelle: Innen, Vorzelt/Innen 2, Aussen, Wetter
  lv_obj_t* homeWetter_ = nullptr;       // Wettertendenz in einem Wort (Uebersicht)
  lv_obj_t* homeCons_ = nullptr;         // Verbrauch im Energiestreifen
  lv_obj_t* homePrice_ = nullptr;        // Strompreis im Energiestreifen
  int32_t climBaseY_ = 64, climStep_ = 46;
  int32_t heroW_ = 984, heroH_ = 212;    // Groesse der Uebersichtskarte (fuer layoutHero)
  void buildViewLevel(lv_obj_t* page, bool pt);
  void buildViewWater(lv_obj_t* page, bool pt);
  void buildViewEnergy(lv_obj_t* page, bool pt);
  void buildViewHistory(lv_obj_t* page, bool pt);
  void updateLevelView(float rollMm, float pitchMm, float widthMm, float lenMm);
  void openLevelSetupModal();
  void openVacationModal();
  static void onLevelSetupOpen(lv_event_t* e);
  static void onLvlSetupMass(lv_event_t* e);
  static void onLvlSetupLern(lv_event_t* e);
  static void onVacationOpen(lv_event_t* e);
  lv_obj_t* lvlAngP_ = nullptr; lv_obj_t* lvlAngR_ = nullptr;     // Winkel laengs / quer
  lv_obj_t* lvlCapP_ = nullptr; lv_obj_t* lvlCapR_ = nullptr;     // Beschreibung dazu
  lv_obj_t* lvlRotP_ = nullptr; lv_obj_t* lvlRotR_ = nullptr;     // gezeichnete Fahrzeuge (werden geneigt)
  lv_obj_t* lvlBodyP_ = nullptr; lv_obj_t* lvlBodyR_ = nullptr;   // Umrandung in Ampelfarbe
  lv_obj_t* lvlHint_ = nullptr;                                   // Hinweis in der Leiste unten
  lv_obj_t* flowCons_ = nullptr;                                  // Verbrauch im Energiefluss
  int32_t waterCardW_ = 0, waterFullW_ = 0;                       // Breite der Wasserkarte einzeln / volle Seite
  bool vacOpen_ = false;
  lv_obj_t* vacKwh_ = nullptr; lv_obj_t* vacWater_ = nullptr; lv_obj_t* vacGas_ = nullptr;   // Werte im Urlaubsdialog
  lv_obj_t* vacHome_[3] = {};                                     // urspruengliche Eltern der Urlaubsanzeigen
  lv_obj_t* eBatGauge_ = nullptr;  // Batterieform auf der Energie-Seite (Querformat)
  lv_obj_t* batFill_ = nullptr;
  lv_obj_t* tankFillHome_ = nullptr;
  lv_obj_t* gasFillHome_ = nullptr;
  uint32_t heroSig_ = 0xFFFFFFFFu;   // letzte Sensorauswahl, nach der gelegt wurde
  // Energie: Zellen und Knoten, die bei abgeschaltetem Modul verschwinden (layoutEnergy)
  lv_obj_t* homeStripCell_[4][2] = {};   // Uebersicht: Wert und Beschriftung je Zelle
  int32_t homeStripW_ = 0;
  lv_obj_t* eNodeSolar_ = nullptr; lv_obj_t* eLineSolar_ = nullptr;
  lv_obj_t* eNodeShore_ = nullptr; lv_obj_t* eLineShore_ = nullptr;
  lv_obj_t* eShoreDayName_ = nullptr;
  struct ERow { lv_obj_t* sep; lv_obj_t* name; lv_obj_t* val; uint8_t mod; };
  ERow eRow_[7] = {};
  int32_t eRowStep_ = 38;
  uint32_t energySig_ = 0xFFFFFFFFu;
  void layoutEnergy();
  void layoutHero();     // untere Gas-Haelfte der Uebersichtskarte
  bool portrait_ = false;            // Hochkant-Oberflaeche aktiv
  lv_obj_t* landPages_[PAGE_COUNT]{};  // Querformat-Seiten (bei Hochkant versteckt)
  lv_obj_t* langBtn_[2][3]{};        // Sprachwahl: [0] Einstellungen, [1] Assistent
  lv_obj_t* orientBtn_[2][4]{};         // Knoepfe der Ausrichtungswahl
  lv_obj_t* gasPctOv_ = nullptr;
  lv_obj_t* gasRangeOv_ = nullptr;
  lv_obj_t* gasFill_ = nullptr;
  lv_obj_t* gasBigKg_ = nullptr;
  lv_obj_t* gasBigRate_ = nullptr;
  lv_obj_t* gasBigNote_ = nullptr;
  lv_obj_t* gasBigSrc_ = nullptr;
  lv_obj_t* gasBigHint_ = nullptr;
  // Gasverbrauch (Restreichweite): gleitendes 24-h-Fenster plus gespeicherter Langzeitmittel
  gasverbrauch::Schaetzer gasSchaetzer_;   // Verlauf der letzten 24 h
  float gasRateKgDay_ = 0.0F;
  bool gasRateLoaded_ = false;
  lv_obj_t* gasDetailHint_ = nullptr;
  lv_obj_t* gasSignal_ = nullptr;      // Empfangsbalken im Kopf des Gas-Details
  lv_obj_t* gasSignalCap_ = nullptr;
  int gasSignalLvl_ = -2;
  lv_obj_t* gasCaption_ = nullptr;      // "Gas - Waage/Mopeka" auf der Kachel
  // Gas-Detail (Antippen der Kachel) und Mopeka-Einstellungen
  bool gasDetailOpen_ = false;
  lv_obj_t* gasDetailLbl_ = nullptr;
  bool mopOpen_ = false;
  lv_obj_t* mopInfoLbl_ = nullptr;
  lv_obj_t* mopSensorLbl_ = nullptr;
  lv_obj_t* mopFillTA_ = nullptr;
  lv_obj_t* mopEmptyTA_ = nullptr;
  lv_obj_t* mopFullTA_ = nullptr;
  lv_obj_t* mopWarnTA_ = nullptr;
  lv_obj_t* mopBattTA_ = nullptr;
  lv_obj_t* senEmptyTA_ = nullptr;      // Senso4s: Leergewicht (kg)
  lv_obj_t* senCapTA_ = nullptr;        // Senso4s: Gasmenge (kg)
  lv_obj_t* senUseBtn_ = nullptr;       // Senso4s: Nutzung (Knopf, wechselt durch)
  uint8_t senUsage_ = 5;                // gewaehlte Nutzung 1..5
  uint8_t senAction_ = 0xFF;            // zuletzt angeforderte Aktion (0 lesen, 1 schreiben, 2 Nullabgleich)
  uint8_t senSeq_ = 0xFF;               // zuletzt gesehene Ergebnisnummer des Sensors
  uint32_t senZeroUntil_ = 0;           // Nullabgleich ist bis dahin "scharf" (millis), 0 = nicht
  uint32_t mopRefreshAt_ = 0;           // Zeitpunkt, an dem leer/voll neu aus dem Bericht gelesen werden
  int gasLowPct_ = 15, gasBattPct_ = 20;
  bool gasWarnLoaded_ = false, gasWarnLow_ = false, gasWarnBatt_ = false;
  bool gasBad_ = false;   // Gas-Werte unplausibel (Modulstatus): Anzeige "--", keine Warnung daraus
  lv_obj_t* gasRange_ = nullptr;
  // Wasser-Kalibrier-Dialog: Leer/Voll werden per Knopf aus dem aktuell
  // gemessenen Abstand uebernommen (kein manuelles Eintippen mehr).
  lv_obj_t* wCalCapTA_ = nullptr;      // Tankvolumen (Liter) - einziges Tippfeld
  lv_obj_t* wCalMeasLbl_ = nullptr;    // live: aktuell gemessener Abstand
  lv_obj_t* wCalEmptyLbl_ = nullptr;   // uebernommener Leerpunkt
  lv_obj_t* wCalFullLbl_ = nullptr;    // uebernommener Vollpunkt
  float wCalEmptyMm_ = 0, wCalFullMm_ = 0;
  bool waterCalOpen_ = false;          // Dialog offen -> Live-Abstand aktualisieren
  // WLAN-Dialog
  lv_obj_t* wifiTA_ = nullptr;
  char wifiSsid_[33] = "";
  bool wifiScanning_ = false;
  uint32_t wifiScanStart_ = 0;
  uint8_t wifiScanRetry_ = 0;
  lv_obj_t* kb_ = nullptr;  // aktuelles Keyboard (folgt Feld-Fokus)
  // Sensor-Schalter (blenden Uebersicht-Werte aus): Innen, Aussen, Vorzelt, Gas
  lv_obj_t* hsInside_ = nullptr;
  lv_obj_t* hsAwning_ = nullptr;
  lv_obj_t* hsOutside_ = nullptr;
  lv_obj_t* gasTile_ = nullptr;
  lv_obj_t* sensorSw_[4] = {};
  bool sensorOn_[4] = {true, true, true, true};
  // Victron-Prioritaet (0 Auto / 1 VE.Direct / 2 BLE)
  lv_obj_t* vBtn_[3] = {};
  int victronSel_ = 0;
  // AP-Konfig-Dialog
  lv_obj_t* apSsidTA_ = nullptr;
  lv_obj_t* apPassTA_ = nullptr;
  lv_obj_t* secPass1TA_ = nullptr;   // Zugriffsschutz: neues Passwort
  lv_obj_t* secPass2TA_ = nullptr;   // Wiederholung
  lv_obj_t* secStateLbl_ = nullptr;
  // Historie-Chart mit Tabs (echte Daten aus /logs/current.csv via deviceLoadHistory)
  lv_obj_t* histChart_ = nullptr;
  lv_chart_series_t* histSeries_ = nullptr;
  lv_chart_series_t* histSeries2_ = nullptr;
  lv_obj_t* histTab_[7] = {};
  lv_obj_t* histPeriodBtn_[2] = {};
  lv_obj_t* histEmptyLbl_ = nullptr;  // "keine Daten"-Hinweis
  lv_obj_t* histAgg_[8] = {};
  lv_obj_t* histPressLbl_ = nullptr;   // Name der Druckzeile: Meereshoehe oder vor Ort
  int histActive_ = 0;                // aktiver Tab (fuer Refresh beim Seitenwechsel)
  uint8_t histPeriod_ = 1;
  void showHistory(int tab);          // Chart aus Verlaufsdaten fuellen
  // Wasserwaage: Keil-/Rad-Anzeige
  lv_obj_t* wedgeText_ = nullptr;
  lv_obj_t* wheelBack_ = nullptr;
  lv_obj_t* wheelFront_ = nullptr;
  lv_obj_t* lvlPitchText_ = nullptr;   // Deichsel-Anzeige (Laengsausgleich, hoch/runter + mm)
  // Fahrzeugmasse (fuer Keil-/Stuetzrad-Berechnung): Breite = Spurweite (Reifen),
  // Laenge = Abstand Achse<->Stuetzrad. Werden an den Sensor uebergeben, der
  // daraus die mm-Ausgleichswerte rechnet.
  lv_obj_t* lvlWidthTA_ = nullptr;
  lv_obj_t* lvlLenTA_ = nullptr;
  lv_obj_t* lvlDimLbl_ = nullptr;   // aktuelle Masse auf der Wasserwaage-Seite
  // Urlaubsmodus: kumulierte Landstromkosten seit Reisebeginn (Baseline in NVS).
  lv_obj_t* urlaubCost_ = nullptr;
  lv_obj_t* urlaubPrice_ = nullptr;
  lv_obj_t* priceTA_ = nullptr;        // Eingabefeld im Strompreis-Dialog
  lv_obj_t* priceCurLbl_ = nullptr;    // aktueller Preis in den Einstellungen
  lv_obj_t* urlaubStart_ = nullptr;
  lv_obj_t* urlaubState_ = nullptr;
  lv_obj_t* eShoreDayKwh_ = nullptr;

  // --- Einrichtungs-Assistent (First-Start-Wizard) ---
  // Vollbild-Overlay ueber Topbar+Seiten. Opak + clickable -> blockiert die
  // normale Navigation, solange der Wizard laeuft. Fortschritt wird nach jedem
  // Schritt persistiert (deviceSetSetupStep), sodass ein Stromausfall den
  // Assistenten an derselben Stelle fortsetzen kann. setupCompleted wird erst
  // ganz am Ende gesetzt.
  static constexpr int kWizSteps = 17;   // Reihenfolge siehe kWs... in KnausUi.cpp
  lv_obj_t* wiz_ = nullptr;
  lv_obj_t* wizTitle_ = nullptr;
  lv_obj_t* wizStepLbl_ = nullptr;
  lv_obj_t* wizProgress_ = nullptr;      // Fortschrittsbalken (Fill)
  int32_t wizBarW_ = 944;                // Breite des Fortschrittsbalkens
  lv_obj_t* wizBody_ = nullptr;          // Inhalt (pro Schritt neu aufgebaut)
  lv_obj_t* wizBack_ = nullptr;
  lv_obj_t* wizNext_ = nullptr;
  lv_obj_t* wizSkip_ = nullptr;
  lv_obj_t* wizLive_ = nullptr;          // Live-Status (BMS/Victron/Level/Abschluss)
  lv_obj_t* wizBrightSlider_ = nullptr;
  lv_obj_t* wizSw_[9] = {};              // Modul-Schalter (Schritt "Module")
  int wizStep_ = 1;
  uint16_t wizModules_ = 0;              // Arbeitskopie der Aktiv-Maske im Wizard

  void buildWizard(lv_obj_t* screen);    // Overlay-Chrome einmalig anlegen
  void startWizard();                    // Wizard einblenden (First-Boot o. Settings)
  void wizShowStep(int step);            // Schritt rendern + Fortschritt speichern
  bool wizCommitStep(int step);          // Schritt-Eingaben validieren/speichern (false = bleib)
  void wizRefreshLive();                 // Live-Status-Schritte aktualisieren (aus update())
  void wizFinish();

  // --- Status-Center + Dashboard-Indikator ---
  // Das Warnsymbol oben rechts zeigt auch den Systemzustand; der Systemstatus (Module +
  // Diagnose) oeffnet sich aus der Warnliste und wird nur bei Sichtbarkeit aktualisiert.
  bool statusOpen_ = false;
  lv_obj_t* statusLinkLbl_ = nullptr;
  lv_obj_t* statusRowState_[kModuleCount] = {};
  lv_obj_t* statusRowMsg_[kModuleCount] = {};
  lv_obj_t* statusDiagLbl_ = nullptr;
  void openStatusModal();
  void refreshStatusModal();
  static void onStatusOpen(lv_event_t* e);

  // --- Warnliste: Symbol mit Anzahl in der Kopfzeile, Antippen oeffnet die Liste ---
  lv_obj_t* warnBtn_ = nullptr;
  lv_obj_t* warnBtnLbl_ = nullptr;
  lv_obj_t* warnList_ = nullptr;
  lv_obj_t* warnFoot_ = nullptr;
  bool warnOpen_ = false;
  uint32_t warnVersion_ = 0;       // zuletzt gezeichneter Stand der Liste
  void buildWarnBadge(lv_obj_t* bar, int32_t x, int32_t y, int32_t w);
  void refreshWarnBadge();
  void openWarnModal();
  void fillWarnList();
  static void onWarnOpen(lv_event_t* e);
  static void onWarnAck(lv_event_t* e);

  // --- Einstellungen der Warnungen und Landstrom-Popup ---
  lv_obj_t* wsTank_[2] = {};
  lv_obj_t* wsAutark_[2] = {};
  lv_obj_t* wsFrost_[3] = {};
  lv_obj_t* wsFuse_[5] = {};
  bool shoreOpen_ = false;
  lv_obj_t* shA_ = nullptr; lv_obj_t* shLimit_ = nullptr; lv_obj_t* shFree_ = nullptr;
  lv_obj_t* shBar_ = nullptr; lv_obj_t* shNote_ = nullptr;
  int32_t shBarW_ = 0;
  void openWarnSettings();
  void openShoreModal();
  void addFuseRow(lv_obj_t* p, int32_t y, int32_t breite);
  void showWarnSettings();
  void refreshShoreModal(const Telemetry& t);
  static void onWarnSettings(lv_event_t* e);
  static void onAutark(lv_event_t* e);
  // Ladesteuerung (Plug am Ladegeraet)
  void openShellyModal();
  void openAcHand();                        // einzelne Befehle von Hand
  void buildKlimaBody();
  void refreshKlima();
  static void onKlima(lv_event_t* e);
  lv_obj_t* klimaBody_ = nullptr;
  uint32_t klimaStand_ = 0;
  void openAbfahrtModal();                  // Datum und Uhrzeit ueber Ziffernfeld
  void zeigeAbfahrtEingabe();
  static void onAbfahrtTaste(lv_event_t* e);
  char abfEingabe_[9] = "";
  lv_obj_t* abfFeld_ = nullptr;
  void refreshLadeModus();                  // dezente Zeile auf der Energie-Seite
  lv_obj_t* eLadeModus_ = nullptr;
  static void onZusatzSwitch(lv_event_t* e);
  void refreshShellyModal();
  void buildShellyBody();
  static void onShellyOpen(lv_event_t* e);
  static void onShellyRolle(lv_event_t* e);
  bool shellyOpen_ = false;
  lv_obj_t* shellyBody_ = nullptr;
  uint32_t shellyStand_ = 0;
  void openLadeModal();
  void refreshLadeModal();
  void buildLadeBody();
  static void onLadeOpen(lv_event_t* e);
  static void onLade(lv_event_t* e);
  bool ladeOpen_ = false;
  lv_obj_t* ladeBody_ = nullptr;
  lv_obj_t* ladeKopf_ = nullptr;
  lv_obj_t* ladeInfo_ = nullptr;
  uint32_t ladeStand_ = 0;             // Kennung dessen, was der Rumpf gerade zeigt
  static void onShoreOpen(lv_event_t* e);
  static void onTankPlace(lv_event_t* e);
  static void onFrostStep(lv_event_t* e);
  static void onFuse(lv_event_t* e);

  // --- Abfahrts-Checkliste (Vollbild) ---
  lv_obj_t* ckList_ = nullptr;
  lv_obj_t* ckProgress_ = nullptr;
  lv_obj_t* ckBar_ = nullptr;
  lv_obj_t* ckNameTA_ = nullptr;
  int32_t ckBarW_ = 0;
  bool ckEdit_ = false;
  uint32_t ckVersion_ = 0;
  void openChecklist();
  void fillChecklist();
  void openChecklistName();
  static void onChecklistOpen(lv_event_t* e);
  static void onChecklistSettings(lv_event_t* e);
  static void onChecklistRow(lv_event_t* e);
  static void onChecklistEdit(lv_event_t* e);
  static void onChecklistReset(lv_event_t* e);
  static void onChecklistResetGo(lv_event_t* e);
  static void onChecklistDelete(lv_event_t* e);
  static void onChecklistAdd(lv_event_t* e);
  static void onChecklistSave(lv_event_t* e);
  static void checklistRefreshCb(void* self);

  // --- CO2 ---
  lv_obj_t* homeCo2_ = nullptr;
  lv_obj_t* climCo2Name_ = nullptr; lv_obj_t* climCo2_ = nullptr;
  lv_obj_t* co2Status_ = nullptr; lv_obj_t* co2ModeBtn_[2] = {}; lv_obj_t* co2AscBtn_[2] = {};
  uint8_t co2SeqSeen_ = 0;
  void openCo2Modal();
  void refreshCo2(const Telemetry& t);
  static void onCo2Open(lv_event_t* e);
  static void onCo2Mode(lv_event_t* e);
  static void onCo2Asc(lv_event_t* e);
  static void onCo2Calibrate(lv_event_t* e);

  // --- versteckter Testmodus ---
  lv_obj_t* testMarke_ = nullptr;
  uint8_t testTipps_ = 0;
  uint32_t testTippAt_ = 0;
  void openTestModal();
  void refreshTest();
  static void onTestTipp(lv_event_t* e);
  static void onTestOpen(lv_event_t* e);
  static void onTestStep(lv_event_t* e);
  static void onTestStart(lv_event_t* e);
  static void testRebuildCb(void* self);

  // --- IR-Klimaanlage ---
  lv_obj_t* homeAc_ = nullptr;
  lv_obj_t* acInfo_ = nullptr;
  lv_obj_t* acNameTA_ = nullptr;
  uint8_t acDialog_ = 0;           // 0 keiner, 1 Bedienung, 2 Einstellungen, 3 Anlernen
  uint32_t acVersion_ = 0;
  int acSlot_ = -1;                // Befehl, der gerade angelernt oder bestaetigt wird
  void openAcPanel();
  void openAcSettings();
  void openAcLearn(int slot);
  void openAcName();
  void refreshAc();
  void acSenden(int slot);
  static void onAcOpen(lv_event_t* e);
  static void onAcSettings(lv_event_t* e);
  static void onAcSend(lv_event_t* e);
  static void onAcMode(lv_event_t* e);
  static void onAcCmd(lv_event_t* e);
  static void onAcDelete(lv_event_t* e);
  static void onAcStep(lv_event_t* e);
  static void onAcAdd(lv_event_t* e);
  static void onAcSave(lv_event_t* e);
  static void onAcRetry(lv_event_t* e);
  static void acRebuildCb(void* self);

  Telemetry last_{};

  void buildTopbar(lv_obj_t* screen);
  void buildHome(lv_obj_t* page);
  void buildLevel(lv_obj_t* page);
  void buildLevelWide(lv_obj_t* page);   // Querformat, 984 x 458
  void buildWater(lv_obj_t* page);
  void buildWaterWide(lv_obj_t* page);   // Querformat, 984 x 458
  void buildEnergy(lv_obj_t* page);
  void buildEnergyWide(lv_obj_t* page);   // Querformat, 984 x 458
  void buildHistory(lv_obj_t* page);
  void buildHistoryWide(lv_obj_t* page);   // Querformat, 984 x 458
  void buildSettings(lv_obj_t* page);
  void showPage(Page page);
  void openBleModal();
  void pollBleModal();
  // Zuordnung von JBD-BMS und Victron. Die Suche laeuft auf dem Sensor-ESP -
  // er ist derjenige, der zu diesen Geraeten Funkkontakt hat. Das Display
  // stoesst sie nur an und zeigt das Ergebnis.
  // Kondensationswarnung: grossflaechig, rot, auf der obersten Ebene und
  // damit auf jeder Seite sichtbar.
  // Einbaulage des Lagesensors einlernen (zwei Schritte).
  void openLernModal();
  void pollLernModal();
  static void onLernOpen(lv_event_t* e);
  static void onLernWaagerecht(lv_event_t* e);
  static void onLernVorn(lv_event_t* e);
  static void onLernManuell(lv_event_t* e);
  static void onLernInvert(lv_event_t* e);
  void feuchteWarnung(const Telemetry& t);
  static void onFeuchteWeg(lv_event_t* e);
  void openPeripheralModal(uint8_t rolle);
  void pollPeripheralModal();
  // Nach der Auswahl wird PROBEWEISE verbunden und das Ergebnis gezeigt, bevor
  // die Adresse dauerhaft gespeichert wird. Mit mehreren Batterien in
  // Reichweite ist das der einzige Weg, der beweist statt zu vermuten: die
  // eigene Batterie erkennt man an Zellenzahl, Kapazitaet und Ladezustand.
  void openPeripheralVerify(const char* mac);
  void openBmsReportModal();   // Fehlersuche: Bericht des Sensors zum BMS
  void openBmsPasswordModal(); // eigenes BMS-Passwort eingeben
  void pollPeripheralVerify();
  // Zuordnung der DS18B20-Fuehler ueber ihre ROM-Adresse. Die Liste wird
  // regelmaessig neu aufgebaut, weil die Messwerte mitlaufen - nur so laesst
  // sich ein Fuehler durch Anfassen erkennen.
  void openRomModal();
  void pollRomModal();
  void pollGasModal();
  void updateGasTile(const Telemetry& t);
  void updateGasPage(const Telemetry& t);
  void openGasDetail();
  void pollGasDetail();
  void updateGasSignal();
  void openMopekaModal();
  void pollMopekaModal();
  void senso4sErgebnis(uint8_t code);     // Meldung nach einer Verbindungsaktion
  void senso4sFelderFuellen();            // Felder und Nutzung aus dem Bericht des Sensors
  void addGasSourceRow(lv_obj_t* panel);
  void addOrientRow(lv_obj_t* panel, int32_t x, int32_t y, int32_t breite, int satz = 0);
  void setOrientation(int ausrichtung);
  void addLangRow(lv_obj_t* panel, int32_t x, int32_t y, int32_t breite, int satz);
  void setLanguage(int sprache);
  void buildPortrait(lv_obj_t* screen);
  void buildHomePortrait(lv_obj_t* page);
  int wizNachbar(int step, int richtung) const;
  // Kurzanleitung ("?") ueber Assistent oder Dialog
  void openHilfe(const char* titel, const char* text);
  static void onWizHelp(lv_event_t* e);
  static void onLadeHelp(lv_event_t* e);
  static void onAcHelp(lv_event_t* e);
  static void onHilfeZu(lv_event_t* e);
  lv_obj_t* hilfe_ = nullptr;
  void portraitLevel(lv_obj_t* page);
  void portraitWater(lv_obj_t* page);
  void portraitEnergy(lv_obj_t* page);
  void portraitHistory(lv_obj_t* page);
  void portraitSettings(lv_obj_t* page);
  static void onOrient(lv_event_t* e);
  static void onLang(lv_event_t* e);
  void setGasSource(uint8_t quelle);
  void openGasSettings();
  void closeModal();
  void openGasModal();
  void openWaterCalModal();
  void openWifiModal();
  void pollWifiScan();
  void openApModal();
  void openSecurityModal();   // Einstellungsschutz (nur lokal am Display)
  void applySensorVisibility();

  static void onNav(lv_event_t* e);
  static void onHotspot(lv_event_t* e);  // Deep-Link von der Silhouette
  static void onScanBle(lv_event_t* e);
  static void onBlePick(lv_event_t* e);
  static void onPeriphBms(lv_event_t* e);
  static void onPeriphVictron(lv_event_t* e);
  static void onPeriphPick(lv_event_t* e);
  static void onPeriphClear(lv_event_t* e);
  static void onPeriphAccept(lv_event_t* e);
  static void onPeriphReject(lv_event_t* e);
  static void onBmsReport(lv_event_t* e);
  static void onBmsPassword(lv_event_t* e);
  static void onBmsPasswordSave(lv_event_t* e);
  static void onRomOpen(lv_event_t* e);
  static void onRomAssignOutside(lv_event_t* e);
  static void onRomAssignAwning(lv_event_t* e);
  static void onAwnLabel(lv_event_t* e);
  lv_obj_t* awnBtn_[2]{};            // Beschriftung des zweiten Fuehlers: Innen 2 / Vorzelt
  static void onGasCalibrate(lv_event_t* e);
  static void onCloseModal(lv_event_t* e);
  static void onToggleAutoDim(lv_event_t* e);
  static void onAutoDimTime(lv_event_t* e);   // Start/Ende/Nacht-% geaendert
  static void onDimMode(lv_event_t* e);       // Feste Zeiten / Sonnenstand
  static void onDimSun(lv_event_t* e);        // Breite, Laenge oder Vorlauf geaendert
  static void onBrightness(lv_event_t* e);
  static void onToggleDemo(lv_event_t* e);
  static void onSettingsCat(lv_event_t* e);   // Untermenue-Kategorie waehlen
  static void onGasOpen(lv_event_t* e);          // Einstellungen der gewaehlten Quelle
  static void onGasDetail(lv_event_t* e);        // Kachel angetippt: Messwerte
  static void onGasSrcOff(lv_event_t* e);
  static void onGasSrcHx(lv_event_t* e);
  static void onGasSrcMop(lv_event_t* e);
  static void onGasSrcSen(lv_event_t* e);
  static void onMopCap5(lv_event_t* e);
  static void onMopCap11(lv_event_t* e);
  static void onMopPick(lv_event_t* e);
  static void onMopMarkEmpty(lv_event_t* e);
  static void onMopMarkFull(lv_event_t* e);
  static void onMopSave(lv_event_t* e);
  static void onSenUse(lv_event_t* e);
  static void onSenRead(lv_event_t* e);
  static void onSenWrite(lv_event_t* e);
  static void onSenZero(lv_event_t* e);
  static void onGasTare(lv_event_t* e);
  static void onGasCap11(lv_event_t* e);
  static void onGasCap5(lv_event_t* e);
  static void onGasSave(lv_event_t* e);
  static void onWaterCalOpen(lv_event_t* e);
  static void onWaterCalSave(lv_event_t* e);
  static void onWaterCalSetEmpty(lv_event_t* e);  // aktuellen Abstand als Leer uebernehmen
  static void onWaterCalSetFull(lv_event_t* e);   // aktuellen Abstand als Voll uebernehmen
  void openLevelCalModal();                       // Fahrzeugmasse eingeben
  static void onLevelCalOpen(lv_event_t* e);
  static void onLevelCalSave(lv_event_t* e);
  void openPriceModal();                          // Strompreis aendern (Einstellungen)
  static void onPriceOpen(lv_event_t* e);
  static void onPriceSave(lv_event_t* e);
  static void onResetTrip(lv_event_t* e);         // Urlaubsmodus: fragt erst den Strompreis ab
  static void onTripStartGo(lv_event_t* e);       // Preis passt: Urlaub starten
  static void onTripPriceEdit(lv_event_t* e);     // Preis aendern
  static void onTripPriceGo(lv_event_t* e);       // neuen Preis speichern und starten
  void openTripStartModal(bool aendern);
  static void onStopTrip(lv_event_t* e);
  static void onKbFocus(lv_event_t* e);  // Keyboard folgt fokussiertem Feld
  static void onWifiOpen(lv_event_t* e);
  static void onWifiPick(lv_event_t* e);
  static void onWifiConnect(lv_event_t* e);
  static void onWifiDisconnect(lv_event_t* e);
  static void onToggleSensor(lv_event_t* e);
  static void onVictronSel(lv_event_t* e);
  static void onApOpen(lv_event_t* e);
  static void onApSave(lv_event_t* e);
  static void onSecurityOpen(lv_event_t* e);
  static void onSecuritySave(lv_event_t* e);
  static void onSecurityClear(lv_event_t* e);
  static void onHistTab(lv_event_t* e);
  static void onHistPeriod(lv_event_t* e);
  // Wizard-Callbacks
  static void onWizNext(lv_event_t* e);
  static void onWizBack(lv_event_t* e);
  static void onWizSkip(lv_event_t* e);
  static void onWizModuleToggle(lv_event_t* e);
  static void onWizBright(lv_event_t* e);
  static void onWizRestart(lv_event_t* e);  // "Assistent erneut starten" (Settings)
  static void onArmOta(lv_event_t* e);
  static void onSdRescan(lv_event_t* e);
  // Zweiter Innensensor am Display: Untermenue unter Einstellungen -> Sensoren
  void openInnenModal();
  void refreshInnenModal(const Telemetry& t);
  void openPhoneModal();      // Handy-App ueber Bluetooth koppeln
  void refreshPhoneModal();
  static void onPhoneOpen(lv_event_t* e);
  static void onPhoneNewCode(lv_event_t* e);
  static void onPhoneForget(lv_event_t* e);
  void refreshInnenSub();
  static void onInnenOpen(lv_event_t* e);
  static void onInnenSwitch(lv_event_t* e);
  static void onInnenVar(lv_event_t* e);
  bool innenOpen_ = false;
  bool phoneOpen_ = false;
  lv_obj_t* phoneCode_ = nullptr;
  lv_obj_t* phoneRest_ = nullptr;
  lv_obj_t* phoneInfo_ = nullptr;
  lv_obj_t* innenSub_ = nullptr;        // Statuszeile unter "Innen am Display" auf der Sensoren-Seite
  lv_obj_t* innenSw_ = nullptr;
  lv_obj_t* innenVarBtn_[2] = {};
  lv_obj_t* innenStatus_ = nullptr;
  lv_obj_t* innenNow_ = nullptr;
  void openClimateModal();
  void refreshClimateModal(const Telemetry& t);
  static void onClimateHistory(lv_event_t* e);
  bool climateOpen_ = false;
  lv_obj_t* climVal_[7] = {};   // Innen 1, Innen 2/Vorzelt, Aussen, Feuchte, Taupunkt, Druck, Hinweis
  lv_obj_t* climSrc_ = nullptr; // (unbenutzt, bleibt fuer die Zeile unter den Kacheln)
  lv_obj_t* climBox_ = nullptr;     // Einzelanzeige Sensor-Box
  lv_obj_t* climDispName_ = nullptr; // Name des Display-Sensors (mit Bausteintyp)
  lv_obj_t* climDisp_ = nullptr;    // Einzelanzeige Display-Sensor
  lv_obj_t* climPressName_ = nullptr;   // "Luftdruck" bzw. "Luftdruck (Meereshoehe)"
  lv_obj_t* climWetter_ = nullptr;      // Wettertendenz in Worten
  lv_obj_t* climWetterInfo_ = nullptr;  // Druckaenderung und Druck vor Ort
  lv_obj_t* hoeheTA_ = nullptr;         // Eingabefeld im Hoehen-Dialog
  void openHoeheModal();
  static void onHoeheOpen(lv_event_t* e);
  static void onHoeheSave(lv_event_t* e);
  static void onHoeheClear(lv_event_t* e);

  // Vollbildanzeige "Funkupdate": ab der Freigabe bis zum Ergebnis
  void buildOtaOverlay(lv_obj_t* screen);
  static void onOtaClose(lv_event_t* e);
  lv_obj_t* otaOv_ = nullptr;
  lv_obj_t* otaHead_ = nullptr;      // grosse Zustandszeile
  lv_obj_t* otaSub_ = nullptr;       // Erklaerung / Meldung
  lv_obj_t* otaFill_ = nullptr;      // Fortschrittsbalken (Fill)
  lv_obj_t* otaPct_ = nullptr;       // Prozent / Datenmenge
  lv_obj_t* otaDetail_ = nullptr;    // Bytes "472 / 750 KB"
  lv_obj_t* otaTimer_ = nullptr;     // Restzeit der Freigabe
  lv_obj_t* otaBtn_ = nullptr;
  lv_obj_t* otaBtnLbl_ = nullptr;
  int32_t otaBarW_ = 896;
  uint32_t otaLastAt_ = 0;           // Drosselung (250 ms)
  uint32_t otaHoldUntil_ = 0;        // Ergebnis noch kurz stehen lassen
  uint8_t otaLastPhase_ = 0;
};
