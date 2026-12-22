// Origin-Pruefung (CSRF) fuer Anmeldung und schreibende Anfragen. Der Code wird beim Lauf
// frisch aus main.cpp extrahiert. Wichtig: das Captive-Portal-Fenster laedt die Seite unter
// dem Namen der OS-Erreichbarkeitspruefung (captive.apple.com), fremde Seiten duerfen es nicht.
#include <cstdio>
#include <cstring>
bool originAllowed(const char* origin, const char* apIp) {
#include "origin.inc"
}
static int fehler = 0;
static void soll(const char* origin, bool erwartet, const char* warum) {
  const bool ist = originAllowed(origin, "192.168.4.1");
  if (ist != erwartet) { ++fehler; printf("  FEHLER: %s (%s) -> %s\n", warum, origin ? origin : "(null)", ist ? "erlaubt" : "abgelehnt"); }
}
int main() {
  soll("", true, "kein Origin (curl, Skripte)");
  soll(nullptr, true, "kein Origin (null)");
  soll("http://192.168.4.1", true, "AP-Adresse");
  soll("http://192.168.4.1:80", true, "AP-Adresse mit Port");
  soll("http://captive.apple.com", true, "Captive-Portal von iOS/macOS");
  soll("http://CAPTIVE.APPLE.COM", true, "Gross-/Kleinschreibung");
  soll("http://connectivitycheck.gstatic.com", true, "Captive-Portal von Android");
  soll("http://www.msftconnecttest.com", true, "Captive-Portal von Windows");
  soll("http://evil.example.com", false, "fremde Seite");
  soll("http://192.168.4.10", false, "anderes Geraet im Netz (Praefix der AP-Adresse)");
  soll("http://192.168.4.1.evil.com", false, "AP-Adresse als Praefix eines fremden Namens");
  soll("http://evil.com/192.168.4.1", false, "AP-Adresse im Pfad");
  soll("http://captive.apple.com.evil.com", false, "Probe-Name als Praefix");
  soll("http://evilcaptive.apple.com", false, "Probe-Name als Endung");
  soll("https://captive.apple.com", false, "https gibt es hier nicht");
  soll("null", false, "Origin 'null' (Sandbox/Datei)");
  soll("http://", false, "leerer Host");
  if (fehler) { printf("  %d Fehler\n", fehler); return 1; }
  printf("  17 Origin-Faelle geprueft\n");
  return 0;
}
