// Regeln der Ladesteuerung (display-esp-next/include/Ladeautomatik.h).
#include <cstdio>
#include "Ladeautomatik.h"
using namespace lade;

static int fehler = 0;
#define PRUEFE(x) do { if (!(x)) { printf("  Zeile %d: %s\n", __LINE__, #x); ++fehler; } } while (0)

static Eingang bms(Profil p, float soc, float v = 13.3F) {
  Eingang e; e.profil = p; e.datenGueltig = true; e.soc = soc; e.spannung = v; e.zelleMin = v / 4; return e;
}

int main() {
  {  // Automatik aus: immer an
    Zustand z; Eingang e = bms(Profil::Aus, 100);
    PRUEFE(entscheide(e, z, 1).laden);
  }
  {  // Fenster 40-70: oben aus, in der Mitte halten, unten wieder an bis oben
    Zustand z;
    PRUEFE(!entscheide(bms(Profil::Standzeit, 72), z, 1).laden);
    PRUEFE(!entscheide(bms(Profil::Standzeit, 55), z, 3600).laden);
    Ausgang a = entscheide(bms(Profil::Standzeit, 39), z, 3600);
    PRUEFE(a.laden && a.grund == Grund::UnterMinimum);
    PRUEFE(entscheide(bms(Profil::Standzeit, 55), z, 3600).laden);
    PRUEFE(!entscheide(bms(Profil::Standzeit, 70), z, 3600).laden);
  }
  {  // Mindestabstand: kein Flattern
    Zustand z;
    entscheide(bms(Profil::Standzeit, 71), z, 1);           // aus
    PRUEFE(!entscheide(bms(Profil::Standzeit, 39), z, 60).laden);
    PRUEFE(entscheide(bms(Profil::Standzeit, 39), z, 1800).laden);
  }
  {  // ohne BMS-Werte: erst halten, nach 5 Minuten laden
    Zustand z;
    entscheide(bms(Profil::Standzeit, 71), z, 1);
    Eingang e = bms(Profil::Standzeit, 71); e.datenGueltig = false;
    PRUEFE(!entscheide(e, z, 60).laden);
    Ausgang a = entscheide(e, z, 300);
    PRUEFE(a.laden && a.grund == Grund::KeineDaten);
  }
  {  // nach dem Start ohne Werte bleibt es an
    Zustand z; Eingang e = bms(Profil::Standzeit, 50); e.datenGueltig = false;
    PRUEFE(entscheide(e, z, 1).laden);
  }
  {  // unsinniger Ladestand gilt als keine Daten
    Zustand z; Eingang e = bms(Profil::Standzeit, 250);
    PRUEFE(entscheide(e, z, 1).grund == Grund::KeineDaten);
  }
  {  // Notladung: kurzer Einbruch zaehlt nicht, anhaltend schon - ohne Mindestabstand
    Zustand z;
    entscheide(bms(Profil::Standzeit, 90), z, 1);
    PRUEFE(!entscheide(bms(Profil::Standzeit, 90, 12.1F), z, 30).laden);
    PRUEFE(!entscheide(bms(Profil::Standzeit, 90, 13.3F), z, 30).laden);
    entscheide(bms(Profil::Standzeit, 90, 12.1F), z, 60);
    Ausgang a = entscheide(bms(Profil::Standzeit, 90, 12.1F), z, 60);
    PRUEFE(a.laden && a.grund == Grund::Notladung);
    PRUEFE(entscheide(bms(Profil::Standzeit, 90, 13.0F), z, 60).grund == Grund::Notladung);
    PRUEFE(entscheide(bms(Profil::Standzeit, 90, 13.4F), z, 60).grund != Grund::Notladung);
  }
  {  // Notladung ueber die Zellspannung
    Zustand z; Eingang e = bms(Profil::Standzeit, 90); e.zelleMin = 2.9F;
    entscheide(bms(Profil::Standzeit, 90), z, 1);
    PRUEFE(entscheide(e, z, 130).grund == Grund::Notladung);
  }
  {  // Jetzt voll laden: bis 100 % und eine Stunde halten, dann einmal melden
    Zustand z; Eingang e = bms(Profil::Standzeit, 80); e.vollJetzt = true;
    PRUEFE(entscheide(e, z, 1).grund == Grund::VollJetzt);
    e.soc = 100;
    PRUEFE(entscheide(e, z, 1800).laden);
    Ausgang a = entscheide(e, z, 1801);
    PRUEFE(a.vollErreicht && !a.laden);
  }
  {  // regelmaessige Vollladung, im Winter nicht
    Zustand z; Eingang e = bms(Profil::Standzeit, 60); e.tageSeitVoll = 21;
    PRUEFE(entscheide(e, z, 1).grund == Grund::Vollladung);
    Zustand z2; e.profil = Profil::Winter;
    PRUEFE(entscheide(e, z2, 1).grund != Grund::Vollladung);
  }
  {  // Solar gleicht eine kleine Delle aus, eine grosse nicht
    Zustand z;
    entscheide(bms(Profil::Standzeit, 71), z, 1);
    Eingang e = bms(Profil::Standzeit, 38); e.solarW = 80;
    PRUEFE(entscheide(e, z, 3600).grund == Grund::SolarReicht);
    e.soc = 29;
    PRUEFE(entscheide(e, z, 3600).laden);
  }
  {  // Ziel 100 %: 99,6 gilt als erreicht
    Zustand z; Eingang e = bms(Profil::Eigenes, 99.6F); e.eigenes = {30, 100};
    PRUEFE(!entscheide(e, z, 1).laden);
  }
  {  // Kaelte: unter 1 Grad aus, auch bei leerer Batterie; erst ab 3 Grad wieder
    Zustand z; Eingang e = bms(Profil::Standzeit, 20, 12.0F); e.tempC = 0.5F;
    Ausgang a = entscheide(e, z, 600);
    PRUEFE(!a.laden && a.grund == Grund::ZuKalt);
    e.tempC = 2.0F; PRUEFE(!entscheide(e, z, 10).laden);
    e.tempC = 3.5F; PRUEFE(entscheide(e, z, 1800).laden);   // nach dem Mindestabstand
  }
  {  // unbekannte Temperatur sperrt nicht
    Zustand z; PRUEFE(entscheide(bms(Profil::Standzeit, 39), z, 1).laden);
  }
  {  // Abfahrt: weit weg gilt das Profil, rechtzeitig wird bis 90 % geladen und gehalten
    Zustand z; Eingang e = bms(Profil::Standzeit, 55); e.abfahrt = true; e.stundenBisAbfahrt = 48;
    e.kapazitaetAh = 100; e.ladeA = 7;
    entscheide(bms(Profil::Standzeit, 71), z, 1);
    PRUEFE(!entscheide(e, z, 3600).laden);
    e.stundenBisAbfahrt = 7;     // 35 Ah / 5,6 A + 1,5 h = 7,75 h
    Ausgang a = entscheide(e, z, 60);
    PRUEFE(a.laden && a.grund == Grund::Abfahrt);
    e.soc = 90; a = entscheide(e, z, 60); PRUEFE(!a.laden && a.grund == Grund::Abfahrt);
    e.soc = 88; PRUEFE(!entscheide(e, z, 60).laden);
    e.soc = 86; PRUEFE(entscheide(e, z, 60).laden);
    e.stundenBisAbfahrt = -3; e.soc = 80; PRUEFE(!entscheide(e, z, 3600).laden);
  }
  PRUEFE(vorlaufStunden(90, 90, 100, 7) == kAbfahrtReserveH);
  {  // Vorhersage: 20 Punkte ueber der Schwelle bei 2 A und 100 Ah = 10 Stunden
    Eingang e = bms(Profil::Reisebereit, 90); e.kapazitaetAh = 100; e.vollTage = 0;
    PRUEFE(std::fabs(stundenBisLaden(e, 2.0F) - 10.0F) < 0.01F);
    PRUEFE(!std::isfinite(stundenBisLaden(e, 0.0F)));               // ohne Verbrauch unbekannt
    e.abfahrt = true; e.stundenBisAbfahrt = 5; e.ladeA = 7; e.abfahrtZiel = 95;
    PRUEFE(stundenBisLaden(e, 2.0F) < 3.0F);                         // Abfahrt kommt frueher
    e.abfahrt = false; e.vollTage = 21; e.tageSeitVoll = 20;
    PRUEFE(std::fabs(stundenBisLaden(e, 0.0F) - 24.0F) < 0.01F);     // Vollladung faellig
    e.profil = Profil::Aus; PRUEFE(!std::isfinite(stundenBisLaden(e, 2.0F)));
  }
  {  // Eingabe der Abfahrt
    struct tm h = {}; h.tm_year = 127; h.tm_mon = 0; h.tm_mday = 2; h.tm_hour = 12; h.tm_isdst = -1;
    const time_t jetzt = mktime(&h);
    PRUEFE(abfahrtAus("03010900", jetzt) == static_cast<uint32_t>(jetzt) + 21U * 3600U);
    PRUEFE(abfahrtAus("01010900", jetzt) > static_cast<uint32_t>(jetzt) + 360U * 86400U);  // naechstes Jahr
    PRUEFE(abfahrtAus("31040900", jetzt) == 0);
    PRUEFE(abfahrtAus("03012500", jetzt) == 0);
    PRUEFE(abfahrtAus("030109", jetzt) == 0);
  }
  PRUEFE(vorlaufStunden(40, 90, 200, 7) > vorlaufStunden(40, 90, 100, 7));
  PRUEFE(begrenzt(0, 500).min == 10 && begrenzt(0, 500).max == 100);
  PRUEFE(begrenzt(80, 50).max == 90);
  // Befunde am Plug
  PRUEFE(befunde(true, false, 100, true, 50, 5) == Befund::Unbekannt);
  PRUEFE(befunde(false, true, 0, true, 50, -2) == Befund::Aus);
  PRUEFE(befunde(true, true, 120, true, 50, 6) == Befund::Laedt);
  PRUEFE(befunde(true, true, 120, true, 50, -1) == Befund::VerbrauchFrisstAlles);
  PRUEFE(befunde(true, true, 2, true, 99, 0) == Befund::Fertig);
  PRUEFE(befunde(true, true, 2, true, 50, -3) == Befund::LaedtNicht);
  PRUEFE(befunde(true, true, 2, false, 0, 0) == Befund::Unbekannt);
  if (fehler) { printf("%d Fehler\n", fehler); return 1; }
  return 0;
}
