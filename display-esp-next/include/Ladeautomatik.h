#pragma once
// Regeln der Landstrom-Ladesteuerung (Plug am Ladegeraet). Reine Logik ohne Arduino, damit sie
// am Rechner geprueft werden kann (tests/host/test_ladeautomatik.cpp).
//
// Grundsatz: im Zweifel LADEN. Das Ladegeraet wird nur ausgeschaltet, wenn gueltige Werte vom
// BMS vorliegen; ohne Werte, ohne Einrichtung oder nach einem Fehler bleibt es an. Der Schutz
// der Batterie bleibt beim BMS - diese Steuerung ist Komfort.

#include <cmath>
#include <cstdint>
#include <cstring>
#include <ctime>

namespace lade {

enum class Profil : uint8_t { Aus = 0, Standzeit, Reisebereit, Winter, Eigenes };

struct Fenster { uint8_t min, max; };   // Ladestand in Prozent

constexpr float kNotSpannungV = 12.4F;     // Notladung unter dieser Batteriespannung ...
constexpr float kNotZelleV = 3.0F;         // ... oder wenn eine Zelle darunter liegt
constexpr float kNotEndeV = 13.2F;         // Notladung endet fruehestens ab hier
constexpr uint32_t kNotVerzoegerungS = 120;  // kurze Spannungseinbrueche (Wechselrichter) ignorieren
constexpr uint32_t kDatenFristS = 300;     // so lange ohne BMS-Werte, dann laden
constexpr uint32_t kMindestSchaltS = 1800; // Abstand zwischen zwei regulaeren Schaltungen
constexpr uint32_t kVollHalteS = 3600;     // bei der Vollladung so lange bei 100 % bleiben
constexpr float kSolarReservePct = 10.0F;  // mit Solarertrag erst so weit unter dem Minimum laden
constexpr float kSolarAktivW = 30.0F;
constexpr float kKaltSperreC = 1.0F;       // LiFePO4 nicht unter 0 Grad laden ...
constexpr float kKaltFreigabeC = 3.0F;     // ... erst ab hier wieder
constexpr float kAbfahrtReserveH = 1.5F;   // Zuschlag fuer das langsame Ende der Ladung
constexpr float kAbfahrtNachlaufH = 2.0F;  // so lange nach der Abfahrtszeit noch bereithalten

inline Fenster fensterFuer(Profil p, Fenster eigenes) {
  switch (p) {
    case Profil::Standzeit:   return {40, 70};
    case Profil::Reisebereit: return {70, 100};
    case Profil::Winter:      return {40, 60};
    case Profil::Eigenes:     return eigenes;
    default:                  return {0, 100};
  }
}

// Eigenes Fenster auf sinnvolle Werte begrenzen: mindestens 10 Punkte Abstand.
inline Fenster begrenzt(int mn, int mx) {
  if (mn < 10) mn = 10;
  if (mn > 90) mn = 90;
  if (mx > 100) mx = 100;
  if (mx < mn + 10) mx = mn + 10;
  return {static_cast<uint8_t>(mn), static_cast<uint8_t>(mx)};
}

enum class Grund : uint8_t {
  Aus = 0,       // Automatik aus -> Ladegeraet an
  KeineDaten,    // BMS fehlt -> an
  Notladung,     // Spannung/Zelle zu niedrig
  VollJetzt,     // Knopf "Jetzt voll laden"
  Vollladung,    // regelmaessige Vollladung faellig
  UnterMinimum,  // laedt bis zum oberen Ziel
  ImFenster,     // Zustand halten
  ObenErreicht,  // Ziel erreicht, aus
  SolarReicht,   // knapp unter Minimum, Solar liefert
  ZuKalt,        // Batterie zu kalt zum Laden -> aus
  Abfahrt        // bis zur Abfahrt auf das Ziel laden und halten
};

struct Eingang {
  Profil profil = Profil::Aus;
  Fenster eigenes{30, 100};
  bool datenGueltig = false;   // BMS liefert aktuelle Werte
  float soc = NAN, spannung = NAN, zelleMin = NAN;
  float solarW = 0;
  bool vollJetzt = false;      // vom Nutzer angefordert
  uint16_t vollTage = 21;      // 0 = keine regelmaessige Vollladung
  uint32_t tageSeitVoll = 0;
  float tempC = NAN;           // Batterietemperatur, NAN = unbekannt
  bool abfahrt = false;        // Abfahrt geplant
  float stundenBisAbfahrt = 0;
  uint8_t abfahrtZiel = 90;
  float kapazitaetAh = 100, ladeA = 7;
};

// Wie viele Stunden vor der Abfahrt muss das Laden beginnen?
inline float vorlaufStunden(float soc, uint8_t ziel, float kapazitaetAh, float ladeA) {
  const float fehlt = static_cast<float>(ziel) - soc;
  if (!(fehlt > 0)) return kAbfahrtReserveH;
  const float a = (std::isfinite(ladeA) && ladeA > 1.0F) ? ladeA : 5.0F;
  const float ah = (std::isfinite(kapazitaetAh) && kapazitaetAh > 10.0F) ? kapazitaetAh : 100.0F;
  return fehlt / 100.0F * ah / (a * 0.8F) + kAbfahrtReserveH;   // 0,8: nebenbei wird verbraucht
}

// Eingabe "TTMMhhmm" (Ortszeit) in Unix-Zeit: der naechste solche Termin nach jetzt.
// 0 = kein gueltiges Datum oder weiter als 366 Tage weg.
inline uint32_t abfahrtAus(const char* z, time_t jetzt) {
  if (!z || std::strlen(z) != 8) return 0;
  for (int i = 0; i < 8; ++i) if (z[i] < '0' || z[i] > '9') return 0;
  auto zahl = [z](int i) { return (z[i] - '0') * 10 + (z[i + 1] - '0'); };
  const int tag = zahl(0), monat = zahl(2), std_ = zahl(4), min = zahl(6);
  if (tag < 1 || tag > 31 || monat < 1 || monat > 12 || std_ > 23 || min > 59) return 0;
  struct tm h;
  localtime_r(&jetzt, &h);
  for (int jahr = h.tm_year; jahr <= h.tm_year + 4; ++jahr) {
    struct tm t = {};
    t.tm_year = jahr; t.tm_mon = monat - 1; t.tm_mday = tag; t.tm_hour = std_; t.tm_min = min; t.tm_isdst = -1;
    const time_t e = mktime(&t);
    if (t.tm_mday != tag || t.tm_mon != monat - 1) continue;   // 31.4., 29.2. ohne Schaltjahr
    if (e <= jetzt) continue;
    return (e - jetzt <= 366L * 86400L) ? static_cast<uint32_t>(e) : 0;
  }
  return 0;
}

// Merker zwischen zwei Takten.
struct Zustand {
  bool laden = true;
  bool aufwaerts = false;      // unter Minimum gewesen, laedt bis Maximum
  bool notladung = false;
  bool vollLauf = false;
  bool kalt = false, abfahrtLauf = false;
  uint32_t ohneDatenS = 0, unterSpannungS = 0, vollGehaltenS = 0;
  uint32_t seitSchaltenS = kMindestSchaltS;
};

struct Ausgang {
  bool laden = true;
  Grund grund = Grund::Aus;
  bool vollErreicht = false;   // einmalig: Vollladung abgeschlossen (Datum merken, Knopf zuruecksetzen)
};

inline Ausgang entscheide(const Eingang& e, Zustand& z, uint32_t dtS) {
  Ausgang a;
  auto add = [dtS](uint32_t& v) { v = (v > 0xFFFFFFFFU - dtS) ? 0xFFFFFFFFU : v + dtS; };
  add(z.seitSchaltenS);
  // Setzt den Schaltzustand. dringend = ohne Mindestabstand (Sicherheit, Nutzerwunsch).
  auto setze = [&](bool an, Grund g, bool dringend) {
    if (an != z.laden) {
      if (!dringend && z.seitSchaltenS < kMindestSchaltS) { a.laden = z.laden; a.grund = Grund::ImFenster; return; }
      z.laden = an;
      z.seitSchaltenS = 0;
    }
    a.laden = z.laden;
    a.grund = g;
  };

  if (e.profil == Profil::Aus) {
    z.aufwaerts = z.notladung = z.vollLauf = z.kalt = z.abfahrtLauf = false;
    z.ohneDatenS = z.unterSpannungS = z.vollGehaltenS = 0;
    setze(true, Grund::Aus, true);
    return a;
  }

  const bool gueltig = e.datenGueltig && std::isfinite(e.soc) && e.soc >= 0 && e.soc <= 100;
  if (!gueltig) {
    add(z.ohneDatenS);
    z.unterSpannungS = z.vollGehaltenS = 0;
    // Nach dem Start ist z.laden true - das bleibt, bis Werte kommen.
    if (z.ohneDatenS >= kDatenFristS) setze(true, Grund::KeineDaten, true);
    else { a.laden = z.laden; a.grund = Grund::KeineDaten; }
    return a;
  }
  z.ohneDatenS = 0;

  // Kaelte geht vor allem anderen: Laden unter 0 Grad beschaedigt die Zellen.
  if (std::isfinite(e.tempC)) {
    if (e.tempC < kKaltSperreC) z.kalt = true;
    else if (e.tempC >= kKaltFreigabeC) z.kalt = false;
  }
  if (z.kalt) { z.unterSpannungS = z.vollGehaltenS = 0; setze(false, Grund::ZuKalt, true); return a; }

  const bool vTief = std::isfinite(e.spannung) && e.spannung > 5.0F && e.spannung < kNotSpannungV;
  const bool zTief = std::isfinite(e.zelleMin) && e.zelleMin > 1.0F && e.zelleMin < kNotZelleV;
  if (vTief || zTief) add(z.unterSpannungS); else z.unterSpannungS = 0;
  if (z.unterSpannungS >= kNotVerzoegerungS) z.notladung = true;

  const Fenster f = fensterFuer(e.profil, e.eigenes);
  if (z.notladung) {
    const bool erholt = !vTief && !zTief && std::isfinite(e.spannung) && e.spannung >= kNotEndeV && e.soc >= f.min;
    if (!erholt) { setze(true, Grund::Notladung, true); z.aufwaerts = true; return a; }
    z.notladung = false;
  }

  const bool vollFaellig = e.vollTage > 0 && e.tageSeitVoll >= e.vollTage && e.profil != Profil::Winter;
  if (e.vollJetzt || vollFaellig) z.vollLauf = true;
  if (z.vollLauf) {
    if (e.soc >= 99.5F) add(z.vollGehaltenS); else z.vollGehaltenS = 0;
    if (z.vollGehaltenS < kVollHalteS) { setze(true, e.vollJetzt ? Grund::VollJetzt : Grund::Vollladung, true); return a; }
    z.vollLauf = false; z.vollGehaltenS = 0; z.aufwaerts = false;
    a.vollErreicht = true;
    setze(e.soc < f.min, Grund::ObenErreicht, true);
    return a;
  }

  // Abfahrt: rechtzeitig beginnen und bis zur Abfahrt nahe am Ziel halten.
  const bool imLauf = e.abfahrt && e.stundenBisAbfahrt > -kAbfahrtNachlaufH &&
                      (z.abfahrtLauf || e.stundenBisAbfahrt <= vorlaufStunden(e.soc, e.abfahrtZiel, e.kapazitaetAh, e.ladeA));
  z.abfahrtLauf = imLauf;
  if (imLauf) {
    const float ziel = e.abfahrtZiel >= 100 ? 99.5F : static_cast<float>(e.abfahrtZiel);
    if (e.soc >= ziel) { setze(false, Grund::Abfahrt, true); return a; }
    if (z.laden || e.soc < ziel - 3.0F) { setze(true, Grund::Abfahrt, true); return a; }
    a.laden = false; a.grund = Grund::Abfahrt;
    return a;
  }

  if (e.soc <= f.min) {
    // Solar darf eine kleine Delle selbst ausgleichen.
    if (!z.laden && e.solarW >= kSolarAktivW && e.soc > f.min - kSolarReservePct) {
      a.laden = false; a.grund = Grund::SolarReicht; return a;
    }
    z.aufwaerts = true;
  }
  // Bei Ziel 100 % meldet das BMS den Wert nicht immer exakt.
  if (e.soc >= (f.max >= 100 ? 99.5F : static_cast<float>(f.max))) {
    z.aufwaerts = false;
    setze(false, Grund::ObenErreicht, false);
    return a;
  }
  if (z.aufwaerts) { setze(true, Grund::UnterMinimum, false); return a; }
  setze(false, Grund::ImFenster, false);
  return a;
}

// Waehrend einer Pause: In wie vielen Stunden wird voraussichtlich wieder geladen?
// verbrauchA = gemittelte Entladung der Batterie (positiv). NAN = nicht vorhersagbar.
// Beruecksichtigt: Ladestand sinkt bis zur Schwelle, geplante Abfahrt, faellige Vollladung.
inline float stundenBisLaden(const Eingang& e, float verbrauchA) {
  if (e.profil == Profil::Aus || !std::isfinite(e.soc)) return NAN;
  const Fenster f = fensterFuer(e.profil, e.eigenes);
  const float ah = (std::isfinite(e.kapazitaetAh) && e.kapazitaetAh > 10.0F) ? e.kapazitaetAh : 100.0F;
  const bool sinkt = std::isfinite(verbrauchA) && verbrauchA >= 0.15F;
  const float prozentJeH = sinkt ? verbrauchA / ah * 100.0F : 0.0F;
  float h = NAN;
  auto frueher = [&h](float x) { if (x < 0) x = 0; if (!std::isfinite(h) || x < h) h = x; };
  float schwelle = static_cast<float>(f.min);
  if (e.abfahrt && e.stundenBisAbfahrt > 0) {
    // Start der Abfahrtsladung; der Ladestand ist bis dahin etwas gesunken.
    float start = e.stundenBisAbfahrt - vorlaufStunden(e.soc, e.abfahrtZiel, ah, e.ladeA);
    const float socDann = e.soc - prozentJeH * (start > 0 ? start : 0);
    start = e.stundenBisAbfahrt - vorlaufStunden(socDann, e.abfahrtZiel, ah, e.ladeA);
    if (start <= 0) {   // laeuft schon: es zaehlt nur noch das Nachladen knapp unter dem Ziel
      const float halten = static_cast<float>(e.abfahrtZiel) - 3.0F;
      if (halten > schwelle) schwelle = halten;
    } else {
      frueher(start);
    }
  }
  if (sinkt) frueher((e.soc - schwelle) / prozentJeH);
  if (e.vollTage > 0 && e.profil != Profil::Winter && e.tageSeitVoll < e.vollTage)
    frueher((e.vollTage - e.tageSeitVoll) * 24.0F);
  return (std::isfinite(h) && h <= 60.0F * 24.0F) ? h : NAN;
}

// ---- Beobachtung des Ladegeraets ueber die Leistung am Plug ----------------

enum class Befund : uint8_t { Unbekannt = 0, Aus, Laedt, VerbrauchFrisstAlles, Fertig, LaedtNicht };

constexpr float kLeerlaufW = 10.0F;   // darunter arbeitet das Ladegeraet nicht

inline Befund befunde(bool sollAn, bool plugOnline, float plugW, bool bmsGueltig, float soc, float strom) {
  if (!plugOnline || !std::isfinite(plugW)) return Befund::Unbekannt;
  if (!sollAn) return Befund::Aus;
  if (plugW >= kLeerlaufW) {
    if (bmsGueltig && std::isfinite(strom) && strom <= 0.3F && soc < 95.0F) return Befund::VerbrauchFrisstAlles;
    return Befund::Laedt;
  }
  if (!bmsGueltig || !std::isfinite(soc)) return Befund::Unbekannt;
  return soc >= 95.0F ? Befund::Fertig : Befund::LaedtNicht;
}

}  // namespace lade
