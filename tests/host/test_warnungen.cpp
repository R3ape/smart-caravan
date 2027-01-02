// Warnliste (Warnungen.h) und Ausloeseregeln (WarnRegeln.h).
#include <cstdio>
#include "Warnungen.h"
#include "WarnRegeln.h"

using namespace warn;
using namespace warnregel;

static int fehler = 0;
#define PRUEFE(bed) do { if (!(bed)) { std::printf("FEHLER Zeile %d: %s\n", __LINE__, #bed); ++fehler; } } while (0)

static Eingang an(Stufe s, uint32_t warten = 0, uint32_t aus = 0) {
  Eingang e = eingang(warten, warten, warten, aus);
  e.daten = true; e.stufe = s;
  return e;
}

static void lebenslauf() {
  Liste l;
  // Mindestdauer: erst nach 10 s aktiv
  l.takt(Id::Frost, an(Stufe::Warnung, 10000, 5000), 1000, 500);
  l.takt(Id::Frost, an(Stufe::Warnung, 10000, 5000), 10999, 500);
  PRUEFE(!l.zustand(Id::Frost).aktiv());
  l.takt(Id::Frost, an(Stufe::Warnung, 10000, 5000), 11000, 777);
  PRUEFE(l.zustand(Id::Frost).stufe == Stufe::Warnung);
  PRUEFE(l.zustand(Id::Frost).startEpoch == 777);
  const uint32_t erste = l.zustand(Id::Frost).seq;
  PRUEFE(l.offen() == 1);

  // Quittieren blendet nur den Hinweis aus
  PRUEFE(l.quittiere(Id::Frost));
  PRUEFE(l.offen() == 0 && l.zustand(Id::Frost).aktiv());

  // Hochstufung hebt die Quittierung auf und bekommt eine neue Nummer
  l.takt(Id::Frost, an(Stufe::Alarm), 20000, 800);
  PRUEFE(l.zustand(Id::Frost).stufe == Stufe::Alarm && !l.zustand(Id::Frost).quittiert);
  PRUEFE(l.zustand(Id::Frost).seq != erste);
  PRUEFE(l.zustand(Id::Frost).startEpoch == 777);   // Beginn des Problems bleibt

  // Abklingen: erst nach der Haltezeit
  l.takt(Id::Frost, an(Stufe::Keine, 0, 5000), 30000, 900);
  l.takt(Id::Frost, an(Stufe::Keine, 0, 5000), 34999, 900);
  PRUEFE(l.zustand(Id::Frost).aktiv());
  l.takt(Id::Frost, an(Stufe::Keine, 0, 5000), 35000, 900);
  PRUEFE(!l.zustand(Id::Frost).aktiv());

  // Wiederkehr erscheint erneut, unquittiert
  l.takt(Id::Frost, an(Stufe::Warnung), 40000, 950);
  PRUEFE(l.offen() == 1 && l.zustand(Id::Frost).seq > erste);

  // Keine Daten: weder ausloesen noch entwarnen
  Eingang ohne = an(Stufe::Alarm); ohne.daten = false;
  l.takt(Id::Frost, ohne, 50000, 960);
  PRUEFE(l.zustand(Id::Frost).stufe == Stufe::Warnung && l.zustand(Id::Frost).keineDaten);
  l.takt(Id::Co2, ohne, 50000, 960);
  PRUEFE(!l.zustand(Id::Co2).aktiv() && l.zustand(Id::Co2).keineDaten);

  // Abgeschaltet: weg
  Eingang aus;
  l.takt(Id::Frost, aus, 60000, 970);
  PRUEFE(!l.zustand(Id::Frost).aktiv() && !l.zustand(Id::Frost).vorhanden);
}

static void ueberlaufUndReihenfolge() {
  Liste l;
  // millis()-Ueberlauf darf die Mindestdauer nicht stoeren
  l.takt(Id::Co2, an(Stufe::Hinweis, 10000), 0xFFFFF000u, 0);
  l.takt(Id::Co2, an(Stufe::Hinweis, 10000), 0x00001000u, 0);
  PRUEFE(!l.zustand(Id::Co2).aktiv());
  l.takt(Id::Co2, an(Stufe::Hinweis, 10000), 0x00002000u, 0);
  PRUEFE(l.zustand(Id::Co2).aktiv());

  l.takt(Id::Frost, an(Stufe::Alarm), 0x3000, 0);
  l.takt(Id::Feuchte, an(Stufe::Warnung), 0x3000, 0);
  Id r[kAnzahl];
  PRUEFE(l.sortiert(r) == 3);
  PRUEFE(r[0] == Id::Frost && r[1] == Id::Feuchte && r[2] == Id::Co2);
  l.quittiere(Id::Frost);
  l.sortiert(r);
  PRUEFE(r[0] == Id::Feuchte && r[2] == Id::Frost);
  PRUEFE(l.hoechsteOffen() == Stufe::Warnung);
}

static void neustart() {
  Liste alt;
  alt.takt(Id::Frost, an(Stufe::Warnung), 1000, 111);
  alt.quittiere(Id::Frost);
  Merker m;
  PRUEFE(alt.zuMerken(Id::Frost, m));

  Liste neu;
  neu.erinnere(Id::Frost, m);
  PRUEFE(!neu.zustand(Id::Frost).aktiv());          // erst die Messung aktiviert wieder
  neu.takt(Id::Frost, an(Stufe::Warnung), 5000, 222);
  PRUEFE(neu.zustand(Id::Frost).seq == m.seq && neu.zustand(Id::Frost).quittiert);
  PRUEFE(neu.zustand(Id::Frost).startEpoch == 111);
  PRUEFE(neu.naechsteSeq() > m.seq);

  // Inzwischen behoben: die Erinnerung verfaellt, das naechste Auftreten ist neu
  Liste weg;
  weg.erinnere(Id::Frost, m);
  weg.takt(Id::Frost, an(Stufe::Keine), 1000, 0);
  Merker leer;
  PRUEFE(!weg.zuMerken(Id::Frost, leer));
  weg.takt(Id::Frost, an(Stufe::Warnung), 2000, 0);
  PRUEFE(weg.zustand(Id::Frost).seq != m.seq && !weg.zustand(Id::Frost).quittiert);

  for (uint8_t i = 0; i < kAnzahl; ++i)
    PRUEFE(idAus(idText(static_cast<Id>(i))) == static_cast<Id>(i));
  PRUEFE(idAus("unbekannt") == Id::Anzahl);
}

static void frostRegel() {
  FrostGrenzen g;
  FrostWerte w;
  w.innenC = 10; w.aussenC = 10; w.wasserProzent = 50;
  PRUEFE(frost(w, g, Stufe::Keine).stufe == Stufe::Keine);
  PRUEFE(frost(w, g, Stufe::Keine).anMs[1] == 10 * kMin);
  w.aussenC = 3.0F;
  PRUEFE(frost(w, g, Stufe::Keine).stufe == Stufe::Hinweis);
  w.innenC = 3.0F;
  PRUEFE(frost(w, g, Stufe::Keine).stufe == Stufe::Warnung);
  w.innenC = 1.0F;
  PRUEFE(frost(w, g, Stufe::Keine).stufe == Stufe::Alarm);
  // Hysterese 1 K
  w.innenC = 1.8F;
  PRUEFE(frost(w, g, Stufe::Alarm).stufe == Stufe::Alarm);
  PRUEFE(frost(w, g, Stufe::Keine).stufe == Stufe::Warnung);
  w.innenC = 3.9F;
  PRUEFE(frost(w, g, Stufe::Warnung).stufe == Stufe::Warnung);
  w.innenC = 4.1F;
  PRUEFE(frost(w, g, Stufe::Warnung).stufe == Stufe::Hinweis);
  // Tank aussen: die Aussentemperatur ist massgeblich
  w.tankAussen = true; w.innenC = 20; w.aussenC = 0.5F;
  PRUEFE(frost(w, g, Stufe::Keine).stufe == Stufe::Alarm);
  // Tank fast leer: nichts; Stand unbekannt: trotzdem warnen
  w.wasserProzent = 5;
  PRUEFE(frost(w, g, Stufe::Keine).stufe == Stufe::Keine && frost(w, g, Stufe::Keine).daten);
  w.wasserProzent = NAN;
  PRUEFE(frost(w, g, Stufe::Keine).stufe == Stufe::Alarm && wasserUnbekannt(w));
  // Ohne massgebliche Temperatur: nicht "alles gut"
  FrostWerte o; o.wasserProzent = 50; o.aussenC = 15;
  PRUEFE(!frost(o, g, Stufe::Keine).daten);
  o.aussenC = 2;
  PRUEFE(frost(o, g, Stufe::Keine).daten && frost(o, g, Stufe::Keine).stufe == Stufe::Hinweis);
}

static void landstromRegel() {
  LandstromWerte w;
  w.leistungW = 1150;
  PRUEFE(fabsf(landstromA(w) - 5.0F) < 0.01F);        // ersatzweise 230 V
  w.spannungV = 200;
  PRUEFE(fabsf(landstromA(w) - 5.75F) < 0.01F);
  w.stromBekannt = true; w.stromA = 4.2F;
  PRUEFE(fabsf(landstromA(w) - 4.2F) < 0.01F);
  w.spannungV = 230;
  PRUEFE(fabsf(freieLeistungW(w, 6) - 414.0F) < 0.5F);
  PRUEFE(freieLeistungW(w, 4) == 0.0F);
  PRUEFE(landstrom(4.7F, 6, Stufe::Keine).stufe == Stufe::Keine);
  PRUEFE(landstrom(4.8F, 6, Stufe::Keine).stufe == Stufe::Warnung);
  PRUEFE(landstrom(5.7F, 6, Stufe::Keine).stufe == Stufe::Alarm);
  PRUEFE(landstrom(4.6F, 6, Stufe::Warnung).stufe == Stufe::Warnung);
  PRUEFE(!landstrom(NAN, 6, Stufe::Keine).daten);
  PRUEFE(landstrom(5, 6, Stufe::Keine).anMs[1] == 30000 && landstrom(5, 6, Stufe::Keine).anMs[2] == 5000);
  PRUEFE(absicherungGueltig(13) && !absicherungGueltig(12));
}

static void uebrigeRegeln() {
  PRUEFE(co2Farbe(999, 0) == 0 && co2Farbe(1000, 0) == 1 && co2Farbe(2000, 0) == 2);
  PRUEFE(co2Farbe(950, 1) == 1 && co2Farbe(899, 1) == 0);
  PRUEFE(co2Farbe(1950, 2) == 2 && co2Farbe(1899, 2) == 1);
  PRUEFE(co2(true, 2100, Stufe::Keine).stufe == Stufe::Warnung);
  PRUEFE(!co2(false, 2100, Stufe::Keine).daten);
  PRUEFE(batterieReserve(19, -2, 20, Stufe::Keine).stufe == Stufe::Warnung);
  PRUEFE(batterieReserve(19, 3, 20, Stufe::Keine).stufe == Stufe::Keine);
  PRUEFE(batterieReserve(21, -2, 20, Stufe::Warnung).stufe == Stufe::Warnung);
  PRUEFE(!batterieReserve(NAN, -2, 20, Stufe::Keine).daten);
}

static void fingerabdruck() {
  Liste l;
  const uint32_t leer = signatur(l);
  Eingang e = an(Stufe::Warnung);
  l.takt(Id::Frost, e, 1000, 0); l.takt(Id::Frost, e, 2000, 0);
  const uint32_t offen = signatur(l);
  PRUEFE(offen != leer);
  l.takt(Id::Frost, e, 3000, 0);
  PRUEFE(signatur(l) == offen);                 // gleiche Lage, gleicher Wert
  l.quittiere(Id::Frost);
  const uint32_t quittiert = signatur(l);
  PRUEFE(quittiert != offen);
  e.stufe = Stufe::Alarm;
  l.takt(Id::Frost, e, 4000, 0); l.takt(Id::Frost, e, 5000, 0);
  PRUEFE(signatur(l) != quittiert);             // hoehere Stufe
  Eingang weg = an(Stufe::Keine);
  l.takt(Id::Frost, weg, 6000, 0); l.takt(Id::Frost, weg, 999000, 0);
  PRUEFE(signatur(l) == leer);                  // beendet
}

static void ladeRegeln() {
  // Laedt nicht: nach einer Minute; ohne Plug bleibt es stehen, ohne Landstrom verfaellt es.
  Liste l;
  l.takt(Id::LadegeraetLaedtNicht, ladenLaedtNicht(true, true, true, false), 0, 0);
  l.takt(Id::LadegeraetLaedtNicht, ladenLaedtNicht(true, true, true, false), 60000, 0);
  PRUEFE(l.zustand(Id::LadegeraetLaedtNicht).stufe == Stufe::Warnung);
  l.takt(Id::LadegeraetLaedtNicht, ladenLaedtNicht(true, false, false, false), 900000, 0);
  PRUEFE(l.zustand(Id::LadegeraetLaedtNicht).aktiv());
  l.takt(Id::LadegeraetLaedtNicht, ladenLaedtNicht(true, false, false, true), 901000, 0);
  l.takt(Id::LadegeraetLaedtNicht, ladenLaedtNicht(true, false, false, true), 1201000, 0);
  PRUEFE(!l.zustand(Id::LadegeraetLaedtNicht).aktiv());
  // Plug offline: erst nach fuenf Minuten, nie ohne Landstrom, nie bei Profil "Aus".
  Liste p;
  p.takt(Id::LadeplugOffline, ladeplugOffline(true, false, false), 0, 0);
  p.takt(Id::LadeplugOffline, ladeplugOffline(true, false, false), 299000, 0);
  PRUEFE(!p.zustand(Id::LadeplugOffline).aktiv());
  p.takt(Id::LadeplugOffline, ladeplugOffline(true, false, false), 300000, 0);
  PRUEFE(p.zustand(Id::LadeplugOffline).stufe == Stufe::Hinweis);
  PRUEFE(ladeplugOffline(true, false, true).stufe == Stufe::Keine);
  PRUEFE(!ladeplugOffline(false, false, false).vorhanden);
  PRUEFE(idAus("ladegeraet_laedt_nicht") == Id::LadegeraetLaedtNicht);
  for (uint8_t i = 0; i < kAnzahl; ++i) PRUEFE(strlen(idText(static_cast<Id>(i))) < 28);   // passt in den Speicher
}

int main() {
  ladeRegeln();
  fingerabdruck();
  lebenslauf();
  ueberlaufUndReihenfolge();
  neustart();
  frostRegel();
  landstromRegel();
  uebrigeRegeln();
  if (fehler) { std::printf("%d Fehler\n", fehler); return 1; }
  std::printf("Warnliste und Regeln: alles in Ordnung\n");
  return 0;
}
