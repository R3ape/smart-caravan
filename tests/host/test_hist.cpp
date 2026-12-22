// Energieintegration mit echten Zeitdifferenzen, Luecken- und Neustarterkennung.
// Logik 1:1 aus deviceLoadHistory().
#include <cstdio>
#include <cmath>
struct Zeile { unsigned long up; long long epoch; float solar; };
struct Erg { double kwh; unsigned gaps; unsigned restarts; long long von, bis; };
Erg lauf(const Zeile* z, int n) {
  Erg e{0,0,0,0,0};
  long long letzteEpoch=0; unsigned long letzteUptime=0; double wh=0; bool ersteZeile=true;
  for (int i=0;i<n;++i) {
    double dtStunden = ersteZeile ? 0.0 : (30.0/3600.0);
    ersteZeile=false;
    if (z[i].epoch > 0 && letzteEpoch > 0) {
      const long long d = z[i].epoch - letzteEpoch;
      if (d > 0 && d < 900) dtStunden = d/3600.0;
      else if (d >= 900) { ++e.gaps; dtStunden = 0; }
    }
    if (z[i].up < letzteUptime) { ++e.restarts; dtStunden = 0; }
    letzteUptime = z[i].up;
    if (z[i].epoch > 0) { if(!e.von) e.von=z[i].epoch; e.bis=z[i].epoch; letzteEpoch=z[i].epoch; }
    if (std::isfinite(z[i].solar)) wh += z[i].solar * dtStunden;
  }
  e.kwh = wh/1000.0; return e;
}
int fehler=0;
void pruef(const char* f, double soll, double ist, double tol=0.0005){
  bool ok=std::fabs(soll-ist)<tol; if(!ok)++fehler;
  printf("  %-52s soll %8.3f  ist %8.3f  %s\n",f,soll,ist,ok?"":"<<< ABWEICHUNG"); }
void pruefI(const char* f, unsigned soll, unsigned ist){
  bool ok=soll==ist; if(!ok)++fehler;
  printf("  %-52s soll %8u  ist %8u  %s\n",f,soll,ist,ok?"":"<<< ABWEICHUNG"); }
int main(){
  const long long T=1757000000;
  // 1) Gleichmaessig 30 s, 1000 W -> 4 Intervalle * 30 s = 2 min = 0,0333 kWh
  Zeile a[]={{1000,T,1000},{2000,T+30,1000},{3000,T+60,1000},{4000,T+90,1000},{5000,T+120,1000}};
  Erg ea=lauf(a,5);
  printf("Gleichmaessiger Betrieb (5 Zeilen a 30 s, 1000 W):\n");
  pruef("Energie [kWh]", 4*30/3600.0*1000/1000.0, ea.kwh);
  pruefI("Luecken", 0, ea.gaps); pruefI("Neustarts", 0, ea.restarts);
  // 2) Luecke von 1 h in der Mitte -> darf NICHT als Verbrauch zaehlen
  Zeile b[]={{1000,T,1000},{2000,T+30,1000},{3000,T+3630,1000},{4000,T+3660,1000}};
  Erg eb=lauf(b,4);
  printf("\nMit 1-Stunden-Luecke (SD-Ausfall):\n");
  pruef("Energie [kWh] - Luecke zaehlt nicht", 2*30/3600.0*1000/1000.0, eb.kwh);
  pruefI("Luecken erkannt", 1, eb.gaps);
  // 3) Neustart: Uptime springt zurueck
  Zeile c[]={{500000,T,1000},{500030,T+30,1000},{1000,T+60,1000},{2000,T+90,1000}};
  Erg ec=lauf(c,4);
  printf("\nMit Geraeteneustart (Uptime springt zurueck):\n");
  pruefI("Neustarts erkannt", 1, ec.restarts);
  pruef("Energie [kWh] - Neustartintervall zaehlt nicht", 2*30/3600.0*1000/1000.0, ec.kwh);
  // 4) Ungleichmaessige Abstaende (60 s statt 30 s) -> echte Differenz zaehlt
  Zeile d[]={{1000,T,600},{2000,T+60,600},{3000,T+120,600}};
  Erg ed=lauf(d,3);
  printf("\nUngleichmaessige Abstaende (2 x 60 s statt 30 s, 600 W):\n");
  pruef("Energie [kWh] - echte Differenz", 2*60/3600.0*600/1000.0, ed.kwh);
  pruef("  (mit pauschalen 30 s waere es)", 2*30/3600.0*600/1000.0, 2*30/3600.0*600/1000.0);
  // 5) Ohne Uhr -> Rueckfall auf 30 s
  Zeile e[]={{1000,0,1000},{2000,0,1000},{3000,0,1000}};
  Erg ee=lauf(e,3);
  printf("\nOhne NTP-Zeit (epoch = 0):\n");
  pruef("Rueckfall auf 30-s-Annahme (2 Intervalle)", 2*30/3600.0*1000/1000.0, ee.kwh);
  printf("\n%s (%d Abweichungen)\n", fehler?"FAIL":"PASS", fehler);
  return fehler?1:0;
}
