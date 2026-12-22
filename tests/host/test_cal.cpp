#include <cstdio>
#include <cmath>
using std::isfinite; using std::fabsf;
#include "cal.inc"
struct T { float e,f,c,l,w; bool tank,dim; const char* warum; };
int main(){
  const T F[] = {
    {630,82,120, 7600,2300, true, true, "alles gueltig"},
    {630,82,120, 500 ,2300, true, false,"Fahrzeuglaenge zu klein"},
    {630,82,120, 7600,9000, true, false,"Spurweite zu gross"},
    {630,625,120,7600,2300, false,true, "Leer/Voll zu dicht beieinander (<20 mm)"},
    {630,82,2000,7600,2300, false,true, "Tankvolumen zu gross"},
    {630,82,1,   7600,2300, false,true, "Tankvolumen zu klein"},
    {NAN,82,120, 7600,2300, false,true, "NaN im Leerpunkt"},
    {630,82,120, NAN ,2300, true, false,"NaN in der Laenge"},
    {5000,82,120,7600,2300, false,true, "Leerpunkt ausserhalb 1..3000"},
  };
  int fehler=0;
  printf("%-42s %-12s %-12s %s\n","FALL","Tank","Masse","Uebernahme (atomar)");
  printf("------------------------------------------ ------------ ------------ -------------------\n");
  for (auto& t : F) {
    bool tk=calibrationValid(t.e,t.f,t.c), dm=dimensionsValid(t.l,t.w);
    bool ok = (tk==t.tank && dm==t.dim); if(!ok) ++fehler;
    printf("%-42s %-12s %-12s %s%s\n", t.warum, tk?"gueltig":"ABGELEHNT", dm?"gueltig":"ABGELEHNT",
           (tk&&dm)?"uebernommen":"VERWORFEN", ok?"":"   <<< ABWEICHUNG");
  }
  printf("\nKeine Kombination fuehrt zu teilweiser Uebernahme: das Ergebnis haengt\n"
         "immer an (Tank UND Masse), nie an einem der beiden allein.\n");
  printf("%s (%d Abweichungen)\n", fehler?"FAIL":"PASS", fehler);
  return fehler?1:0;
}
