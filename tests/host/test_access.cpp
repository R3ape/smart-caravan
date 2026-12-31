#include <cstdio>
#include <string>
struct String : std::string { String(const char* s):std::string(s){} 
  bool startsWith(const char* p) const { return rfind(p,0)==0; } };
inline bool operator==(const String& a,const char* b){return a.compare(b)==0;}
bool needsAuth(const String& uri) {
#include "needsauth.inc"
}
#include "routes.inc"
// Middleware-Entscheidung nachgebildet (main.cpp, beginWeb)
enum Ergebnis { DURCH, VERBOTEN_403, ANMELDUNG_401 };
Ergebnis entscheide(const char* uri, bool vomAp, bool passwortGesetzt, bool angemeldet) {
  if (!needsAuth(String(uri))) return DURCH;
  if (!vomAp) return VERBOTEN_403;
  if (!passwortGesetzt) return DURCH;
  return angemeldet ? DURCH : ANMELDUNG_401;
}
const char* n(Ergebnis e){return e==DURCH?"durch":e==VERBOTEN_403?"403":"401";}
int main(){
  int fehler=0;
  printf("Anforderung: Startseite/Wasserwaage immer offen, Konfiguration nur ueber AP + Passwort\n\n");
  struct { const char* uri; bool ap; bool pw; bool auth; Ergebnis soll; const char* warum; } F[] = {
    // Startseite und Wasserwaage: IMMER offen, auch mit gesetztem Passwort
    {"/",              true,  true,  false, DURCH,         "Startseite ueber AP ohne Anmeldung"},
    {"/waage",         true,  true,  false, DURCH,         "Wasserwaage ueber AP ohne Anmeldung"},
    {"/api/telemetry", true,  true,  false, DURCH,         "Messwerte fuer die Wasserwaage-Seite"},
    {"/api/time",      true,  true,  false, DURCH,         "Uhr-Knopf auf der Wasserwaage-Seite"},
    {"/van-rear.jpg",  true,  true,  false, DURCH,         "Grafik der Wasserwaage-Seite"},
    // Konfiguration ueber AP
    {"/full",          true,  false, false, DURCH,         "Konfig, Schutz noch nicht eingerichtet"},
    {"/full",          true,  true,  false, ANMELDUNG_401, "Konfig ueber AP, nicht angemeldet"},
    {"/full",          true,  true,  true,  DURCH,         "Konfig ueber AP, angemeldet"},
    {"/api/config/ap", true,  true,  true,  DURCH,         "AP-Aenderung ueber AP, angemeldet"},
    // Aus dem externen Netz: NIE, auch nicht mit Passwort
    {"/full",          false, true,  true,  VERBOTEN_403,  "Konfig aus dem Heim-LAN"},
    {"/api/config/ap", false, true,  true,  VERBOTEN_403,  "AP-Aenderung aus dem Heim-LAN"},
    {"/api/backup",    false, true,  true,  VERBOTEN_403,  "Backup aus dem Heim-LAN"},
    {"/api/history.csv",false,true,  true,  VERBOTEN_403,  "Verlaufsexport aus dem Heim-LAN"},
    {"/full",          false, false, false, VERBOTEN_403,  "Konfig aus dem LAN, ohne Passwort"},
    // Anzeige bleibt auch aus dem LAN erreichbar (unkritisch, keine Konfig)
    {"/",              false, true,  false, DURCH,         "Startseite aus dem LAN"},
    {"/api/status",    false, true,  false, DURCH,         "Statusanzeige aus dem LAN"},
    {"/api/warnings",  true,  true,  false, DURCH,         "Warnliste lesen ohne Anmeldung"},
    {"/api/warnings/ack", true, true, false, ANMELDUNG_401, "Quittieren nur angemeldet"},
    // Unbekannte Pfade
    {"/irgendwas",     true,  true,  false, DURCH,         "Captive-Portal-Fallback"},
    {"/api/neu",       false, true,  true,  VERBOTEN_403,  "neue API-Route, fail-closed"},
    {"/api/neu",       true,  true,  false, ANMELDUNG_401, "neue API-Route ueber AP"},
  };
  printf("%-18s %-4s %-4s %-6s %-6s %-6s  %s\n","URI","AP","PW","Anmld","soll","ist","Fall");
  printf("------------------ ---- ---- ------ ------ ------  ----\n");
  for (auto& f : F) {
    Ergebnis ist = entscheide(f.uri, f.ap, f.pw, f.auth);
    bool ok = ist==f.soll; if(!ok) ++fehler;
    printf("%-18s %-4s %-4s %-6s %-6s %-6s  %s%s\n", f.uri, f.ap?"ja":"nein", f.pw?"ja":"nein",
           f.auth?"ja":"nein", n(f.soll), n(ist), f.warum, ok?"":"   <<< ABWEICHUNG");
  }
  printf("\n%s (%d Abweichungen)\n", fehler?"FAIL":"PASS", fehler);
  return fehler?1:0;
}
