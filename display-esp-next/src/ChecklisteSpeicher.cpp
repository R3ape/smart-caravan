#include "ChecklisteSpeicher.h"

#include <ArduinoJson.h>
#include <Preferences.h>

#include "I18n.h"

namespace {

check::Liste g_liste;
Preferences g_speicher;
bool g_offen = false;

void sichern() {
  if (!g_offen) return;
  // Preferences/NVS beschreiben den Flash nur, wenn sich ein Wert geaendert hat; bei den
  // eigenen Punkten wird vorher selbst verglichen.
  g_speicher.putUInt("an", g_liste.an);
  g_speicher.putUInt("aus", g_liste.aus);
  g_speicher.putUShort("nr", g_liste.naechsteNr);
  check::Eigen alt[check::kEigeneMax];
  if (g_speicher.getBytes("eigene", alt, sizeof(alt)) != sizeof(alt) ||
      memcmp(alt, g_liste.eigene, sizeof(alt)) != 0)
    g_speicher.putBytes("eigene", g_liste.eigene, sizeof(g_liste.eigene));
}

bool nachAenderung(bool ok) {
  if (ok) sichern();
  return ok;
}

}  // namespace

namespace checkliste {

void begin() {
  g_offen = g_speicher.begin("check", false);
  if (!g_offen) return;
  g_liste.an = g_speicher.getUInt("an", 0);
  g_liste.aus = g_speicher.getUInt("aus", 0);
  g_liste.naechsteNr = g_speicher.getUShort("nr", 1);
  check::Eigen e[check::kEigeneMax];
  if (g_speicher.getBytes("eigene", e, sizeof(e)) == sizeof(e)) {
    memcpy(g_liste.eigene, e, sizeof(e));
    for (check::Eigen& p : g_liste.eigene) p.name[check::kNameMax - 1] = '\0';
  }
}

void tick(const Telemetry& t) {
  g_liste.setzeStrom(!t.shoreConfigured ? check::Strom::NichtEingerichtet
                     : t.shoreOnline ? check::Strom::Verbunden : check::Strom::VermutlichGetrennt);
  // Wieder am Strom: ein frueher gesetzter Haken gilt nicht mehr.
  if (g_liste.haengtAmStrom()) nachAenderung(g_liste.hake(check::kStandard[check::kLandstrom].id, false));
}

const check::Liste& liste() { return g_liste; }
bool hake(const char* id, bool wert) { return nachAenderung(g_liste.hake(id, wert)); }
bool blende(const char* id, bool versteckt) { return nachAenderung(g_liste.blende(id, versteckt)); }
bool neu(const char* name) { return nachAenderung(g_liste.neu(name)); }
bool loesche(const char* id) { return nachAenderung(g_liste.loesche(id)); }
void zuruecksetzen() { g_liste.zuruecksetzen(); sichern(); }

const char* stromHinweis(const check::Punkt& p) {
  if (p.eigen || strcmp(p.id, check::kStandard[check::kLandstrom].id) != 0) return "";
  if (g_liste.strom() == check::Strom::Verbunden) return "Landstrom noch verbunden";
  if (g_liste.strom() == check::Strom::VermutlichGetrennt) return "vermutlich getrennt";
  return "";
}

String json() {
  DynamicJsonDocument doc(8192);
  int fertig = 0, gesamt = 0;
  g_liste.fortschritt(fertig, gesamt);
  doc["done"] = fertig;
  doc["total"] = gesamt;
  doc["shore"] = g_liste.strom() == check::Strom::Verbunden ? "connected"
               : g_liste.strom() == check::Strom::VermutlichGetrennt ? "probably_disconnected" : "not_configured";
  doc["max_custom"] = check::kEigeneMax;
  JsonArray arr = doc.createNestedArray("items");
  check::Punkt p;
  for (int i = 0; i < g_liste.anzahl(); ++i) {
    if (!g_liste.punkt(i, p)) continue;
    JsonObject o = arr.createNestedObject();
    o["id"] = String(p.id);
    o["title"] = p.eigen ? String(p.name) : String(tr(p.name));
    o["checked"] = p.an;
    o["hidden"] = p.aus;
    o["custom"] = p.eigen;
    o["locked"] = p.gesperrt;
    o["hint"] = String(tr(stromHinweis(p)));
  }
  String out;
  serializeJson(doc, out);
  return out;
}

void loeschen() {
  if (g_offen) g_speicher.clear();
}

}  // namespace checkliste
