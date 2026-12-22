#include <cstdio>
#include <cstdlib>
// Parselogik woertlich aus deviceLoadHistory()
static int parse(const char* line, unsigned long& up, long long& epoch, int& gueltig,
                 float& inside, float& outside, float& awning, float& pitch, float& roll,
                 float& water, float& waterpct, float& batt, float& solar, float& shore) {
  int n = sscanf(line, "%lu;%lld;%d;%f;%f;%f;%f;%f;%f;%f;%f;%f;%f",
                 &up, &epoch, &gueltig, &inside, &outside, &awning, &pitch, &roll,
                 &water, &waterpct, &batt, &solar, &shore);
  if (n != 13) {
    epoch = 0; gueltig = 1;
    n = sscanf(line, "%lu;%f;%f;%f;%f;%f;%f;%f;%f;%f;%f",
               &up, &inside, &outside, &awning, &pitch, &roll, &water, &waterpct,
               &batt, &solar, &shore);
    n = (n == 11) ? 13 : n;
  }
  return n;
}
int main(){
  // shoreSoll ist der Pruefstein: es ist das LETZTE der 13 Felder. Ohne ihn
  // faellt eine in der MITTE eingeschobene Spalte nicht auf - inside und
  // gueltig stehen davor und blieben richtig, waehrend alles dahinter
  // verrutscht waere.
  struct { const char* name; const char* line; bool ok; float insideSoll; int gueltigSoll; float shoreSoll; } F[] = {
   {"ALT (11 Spalten)", "123456;21.40;16.80;18.20;3.10;-2.50;81.00;67.50;13.35;210.00;0.00", true, 21.40f, 1, 0.00f},
   {"NEU (13 Spalten)", "123456;1757000000;1;21.40;16.80;18.20;3.10;-2.50;81.00;67.50;13.35;210.00;0.00", true, 21.40f, 1, 0.00f},
   {"NEU, ungueltig",   "123456;1757000000;0;21.40;16.80;18.20;3.10;-2.50;81.00;67.50;13.35;210.00;0.00", true, 21.40f, 0, 0.00f},
   {"NEU ohne Uhrzeit", "123456;0;1;21.40;16.80;18.20;3.10;-2.50;81.00;67.50;13.35;210.00;0.00", true, 21.40f, 1, 0.00f},
   {"NEU mit nan",      "123456;1757000000;1;nan;16.80;18.20;3.10;-2.50;81.00;67.50;13.35;210.00;0.00", true, 0.0f, 1, 0.00f},
   // Seit Fassung mit Feuchte: ZWEI Spalten mehr, aber ANGEHAENGT. Sie duerfen
   // den Leser nicht stoeren - haetten sie in der Mitte gestanden, stuende die
   // Feuchte als Nickwinkel im Diagramm.
   {"15 Spalten",       "123456;1757000000;1;21.40;16.80;18.20;3.10;-2.50;81.00;67.50;13.35;210.00;0.00;55.0;11.80", true, 21.40f, 1, 0.00f},
   // Ohne Feuchtefuehler bleiben die beiden Felder LEER - auch das darf die
   // Auswertung der vorderen Spalten nicht kippen.
   {"15 Sp., leer",     "123456;1757000000;1;21.40;16.80;18.20;3.10;-2.50;81.00;67.50;13.35;210.00;0.00;;", true, 21.40f, 1, 0.00f},
   {"Kopfzeile",        "uptime_ms;epoch_s;valid;inside_c", false, 0, 0, 0},
   {"abgeschnitten",    "123456;1757000000;1;21.40", false, 0, 0, 0},
  };
  int fehler=0;
  printf("%-20s %-10s %-10s %-10s %-8s %s\n","FALL","erkannt","Spalten","gueltig","inside","shore");
  printf("-------------------- ---------- ---------- ---------- ------\n");
  for (auto& f : F) {
    unsigned long up; long long ep; int g; float a,b,c,d,e,w,wp,bt,so,sh;
    int n = parse(f.line, up, ep, g, a, b, c, d, e, w, wp, bt, so, sh);
    bool erkannt = (n == 13);
    bool ok = (erkannt == f.ok) && (!erkannt || (g == f.gueltigSoll && sh == f.shoreSoll));
    if(!ok) ++fehler;
    printf("%-20s %-10s %-10d %-10s %-8.2f %.2f%s\n", f.name, erkannt?"ja":"nein", n,
           erkannt?(g?"ja":"nein"):"-", erkannt?a:0.0f, erkannt?sh:0.0f,
           ok?"":"   <<< ABWEICHUNG");
  }
  printf("\n%s (%d Abweichungen)\n", fehler?"FAIL":"PASS", fehler);
  return fehler?1:0;
}
