// Prueft die Trennung Lebensdauer / Tag / Reise und die Sonderfaelle.
// Die Logik ist 1:1 aus updateShoreEnergy() uebernommen.
#include <cstdio>
#include <cmath>
#include <map>
#include <string>
static std::map<std::string,float> pf; static std::map<std::string,int> pi;
static float  prefFloat(const char* k, float d){ auto i=pf.find(k); return i==pf.end()?d:i->second; }
static int    prefInt  (const char* k, int   d){ auto i=pi.find(k); return i==pi.end()?d:i->second; }
struct { void putFloat(const char* k,float v){pf[k]=v;} void putInt(const char* k,int v){pi[k]=v;} } displayPrefs;
struct Tel { float energyPricePerKwh=0.40f, shoreCostToday=0, shoreKwhToday=0, shoreKwhTrip=0; bool shoreDayKnown=false; };
static bool uhrGueltigG=true; static int heuteG=100;

void updateShoreEnergy(Tel& n, float zaehlerKwh) {
  const bool uhrGueltig = uhrGueltigG;
  int heute = uhrGueltig ? heuteG : -1;
  float basis = prefFloat("shoreDayKwh", NAN);
  const int basisTag = prefInt("shoreDayYd", -1);
  if (std::isfinite(basis) && zaehlerKwh + 0.001f < basis) basis = NAN;          // Zaehlerreset
  if (!std::isfinite(basis) || (heute >= 0 && basisTag >= 0 && heute != basisTag)) {
    basis = zaehlerKwh;
    displayPrefs.putFloat("shoreDayKwh", basis);
    if (heute >= 0) displayPrefs.putInt("shoreDayYd", heute);
  } else if (heute >= 0 && basisTag < 0) displayPrefs.putInt("shoreDayYd", heute);
  const float heuteKwh = zaehlerKwh - basis;
  n.shoreKwhToday = heuteKwh > 0 ? heuteKwh : 0;
  n.shoreDayKnown = uhrGueltig;
  n.shoreCostToday = n.shoreKwhToday * n.energyPricePerKwh;
  const float reiseBasis = prefFloat("tripKwh", NAN);
  n.shoreKwhTrip = std::isfinite(reiseBasis) && zaehlerKwh > reiseBasis ? zaehlerKwh - reiseBasis : 0;
}
static int fehler=0;
static void pruef(const char* fall, float soll, float ist) {
  const bool ok = std::fabs(soll-ist) < 0.005f; if(!ok) ++fehler;
  printf("  %-48s soll %8.2f  ist %8.2f  %s\n", fall, soll, ist, ok?"":"<<< ABWEICHUNG");
}
int main(){
  Tel n;
  printf("Einheiten:\n");
  pruef("Gen2  1234,5 Wh  -> kWh", 1.2345f, (float)(1234.5/1000.0));
  pruef("Gen1  1234,5 Wmin -> kWh (Faktor 60!)", 0.0205750f, (float)(1234.5/60000.0));
  printf("\nTages- und Reiseenergie (Zaehlerstand des Geraets in kWh):\n");
  updateShoreEnergy(n, 500.0f);  pruef("erste Messung bei Lebensdauer 500 -> heute 0", 0.0f, n.shoreKwhToday);
  updateShoreEnergy(n, 502.5f);  pruef("nach 2,5 kWh -> heute 2,5", 2.5f, n.shoreKwhToday);
  pruef("  Kosten heute bei 0,40 EUR/kWh", 1.00f, n.shoreCostToday);
  pf["tripKwh"] = 495.0f;
  updateShoreEnergy(n, 502.5f);  pruef("Reise seit Basis 495 -> 7,5", 7.5f, n.shoreKwhTrip);
  heuteG = 101;                                  // Tageswechsel
  updateShoreEnergy(n, 503.0f);  pruef("nach Mitternacht -> heute 0", 0.0f, n.shoreKwhToday);
  updateShoreEnergy(n, 504.2f);  pruef("danach 1,2 kWh -> heute 1,2", 1.2f, n.shoreKwhToday);
  pruef("  Reise laeuft weiter", 9.2f, n.shoreKwhTrip);
  updateShoreEnergy(n, 0.3f);    pruef("Zaehler zurueckgesetzt -> heute 0 (nicht negativ)", 0.0f, n.shoreKwhToday);
  updateShoreEnergy(n, 1.1f);    pruef("nach Reset weiterzaehlen -> heute 0,8", 0.8f, n.shoreKwhToday);
  uhrGueltigG = false; pf.clear(); pi.clear();
  updateShoreEnergy(n, 10.0f);
  printf("  %-48s %s\n", "ohne NTP: day_known", n.shoreDayKnown ? "true <<< ABWEICHUNG" : "false");
  if (n.shoreDayKnown) ++fehler;
  updateShoreEnergy(n, 11.5f);  pruef("ohne NTP: 'seit Start' zaehlt trotzdem", 1.5f, n.shoreKwhToday);
  printf("\n%s (%d Abweichungen)\n", fehler?"FAIL":"PASS", fehler);
  return fehler?1:0;
}
