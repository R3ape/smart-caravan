// Prueft die Uebersetzungstabellen: sortiert (Voraussetzung der Binaersuche), keine leeren
// Eintraege, gleiche Platzhalter in allen Sprachen, Rueckfall auf Deutsch und - wichtig fuer die
// Anzeige - nur Zeichen, die die Schrift der Oberflaeche kennt (ASCII, Ä Ö Ü ä ö ü ß ° · – →).
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "I18n.h"

static int fehler = 0;
static void pruefe(bool ok, const std::string& was) {
  if (!ok) { ++fehler; printf("  FEHLER: %s\n", was.c_str()); }
}

static std::vector<std::string> platzhalter(const char* s) {
  std::vector<std::string> v;
  for (const char* p = s; *p; ++p) {
    if (*p != '%') continue;
    if (p[1] == '%') { ++p; continue; }
    std::string t = "%"; ++p;
    while (*p && strchr("-+ #0123456789.", *p)) t += *p++;
    while (*p && strchr("hlz", *p)) t += *p++;
    if (*p) t += *p;
    v.push_back(t);
    if (!*p) break;
  }
  return v;
}

// Unicode-Zeichen aus UTF-8 lesen
static bool erlaubt(const char* s, std::string& schlecht) {
  for (const unsigned char* p = (const unsigned char*)s; *p;) {
    if (*p < 0x80) { ++p; continue; }
    unsigned cp = 0; int n = 0;
    if ((*p & 0xE0) == 0xC0) { cp = *p & 0x1F; n = 1; }
    else if ((*p & 0xF0) == 0xE0) { cp = *p & 0x0F; n = 2; }
    else { schlecht = "ungueltiges UTF-8"; return false; }
    for (int i = 0; i < n; ++i) cp = (cp << 6) | (p[1 + i] & 0x3F);
    p += n + 1;
    const bool ok = cp == 0xC4 || cp == 0xD6 || cp == 0xDC || cp == 0xE4 || cp == 0xF6 || cp == 0xFC ||
                    cp == 0xDF || cp == 0xB0 || cp == 0xB7;   // Umlaute, ss, Grad, Mittelpunkt
    if (!ok) { char b[32]; snprintf(b, sizeof(b), "U+%04X", cp); schlecht = b; return false; }
  }
  return true;
}

int main() {
  const size_t n = i18nCount();
  pruefe(n > 300, "zu wenige Eintraege");
  for (size_t i = 1; i < n; ++i)
    pruefe(strcmp(i18nKey(i - 1), i18nKey(i)) < 0, std::string("nicht sortiert/doppelt: ") + i18nKey(i));

  for (int lang = LANG_EN; lang <= LANG_NL; ++lang) {
    i18nSetLanguage((uint8_t)lang);
    for (size_t i = 0; i < n; ++i) {
      const char* de = i18nKey(i);
      const char* t = tr(de);
      pruefe(t && t[0], std::string("leer: ") + de);
      pruefe(platzhalter(de) == platzhalter(t), std::string("Platzhalter verschieden: ") + de);
      std::string schlecht;
      pruefe(erlaubt(t, schlecht), "Zeichen " + schlecht + " nicht in der Schrift: " + t);
      // Zeilenumbrueche muessen erhalten bleiben (Layout)
      size_t a = 0, b = 0;
      for (const char* p = de; *p; ++p) a += (*p == '\n');
      for (const char* p = t; *p; ++p) b += (*p == '\n');
      pruefe(a == b, std::string("Zeilenzahl verschieden: ") + de);
    }
  }
  i18nSetLanguage(LANG_EN);
  pruefe(strcmp(tr("Speichern"), "Save") == 0, "Speichern -> Save");
  pruefe(strcmp(tr("Es gibt keine Uebersetzung dafuer"), "Es gibt keine Uebersetzung dafuer") == 0, "Rueckfall");
  i18nSetLanguage(LANG_NL);
  pruefe(strcmp(tr("Speichern"), "Opslaan") == 0, "Speichern -> Opslaan");
  i18nSetLanguage(LANG_DE);
  pruefe(strcmp(tr("Speichern"), "Speichern") == 0, "Deutsch bleibt");
  i18nSetLanguage(99);
  pruefe(i18nLanguage() == LANG_DE, "ungueltige Sprache -> Deutsch");

  if (fehler) { printf("  %d Fehler\n", fehler); return 1; }
  printf("  %zu Eintraege in 3 Sprachen geprueft\n", n);
  return 0;
}
