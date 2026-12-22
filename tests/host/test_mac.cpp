#include <cstdio>
#include <cstring>
#include <cstdint>
#include "mac.inc"
struct T { const char* in; bool soll; const char* warum; };
int main(){
  const T F[] = {
    {"aa:bb:cc:dd:ee:ff", true,  "gueltig, klein"},
    {"AA:BB:CC:DD:EE:FF", true,  "gueltig, gross"},
    {"00:00:00:00:00:00", true,  "gueltig, alles null"},
    {"3c:71:bf:12:34:56", true,  "typische Espressif-MAC (erfundener Wert)"},
    {"1ff:2:3:4:5:6",     false, "Feld > 0xFF (wurde vorher auf 0xFF gekuerzt)"},
    {"aa:bb:cc:dd:ee:ff-muell", false, "Resttext dahinter"},
    {"aa:bb:cc:dd:ee",    false, "nur fuenf Felder"},
    {"aa:bb:cc:dd:ee:ff:00", false, "sieben Felder"},
    {"a:bb:cc:dd:ee:ff",  false, "einstelliges Feld"},
    {"aa-bb-cc-dd-ee-ff", false, "falsches Trennzeichen"},
    {"aa:bb:cc:dd:ee:gg", false, "kein Hex"},
    {"",                  false, "leer"},
    {"aa:bb:cc:dd:ee:ff ",false, "Leerzeichen dahinter"},
    {" aa:bb:cc:dd:ee:ff",false, "Leerzeichen davor"},
    {"aabbccddeeff",      false, "ohne Trennzeichen"},
    {"aa::cc:dd:ee:ff",   false, "leeres Feld"},
  };
  int fehler=0;
  printf("%-26s %-6s %-6s  %s\n","EINGABE","soll","ist","Fall");
  printf("-------------------------- ------ ------  ----\n");
  for (auto& f : F) {
    uint8_t out[6];
    bool ist = parseMac(f.in, out);
    bool ok = ist==f.soll; if(!ok) ++fehler;
    printf("%-26s %-6s %-6s  %s%s\n", f.in[0]?f.in:"(leer)", f.soll?"ja":"nein", ist?"ja":"nein",
           f.warum, ok?"":"   <<< ABWEICHUNG");
  }
  // Rueckgabe bei Fehlschlag muss genullt sein
  uint8_t out[6]; memset(out,0xAA,6); parseMac("kaputt",out);
  bool genullt=true; for(int i=0;i<6;++i) if(out[i]) genullt=false;
  if(!genullt){++fehler;printf("!! Ausgabe bei Fehlschlag nicht genullt\n");}
  else printf("\nAusgabe bei Fehlschlag genullt: ja\n");
  printf("%s (%d Abweichungen)\n", fehler?"FAIL":"PASS", fehler);
  return fehler?1:0;
}
