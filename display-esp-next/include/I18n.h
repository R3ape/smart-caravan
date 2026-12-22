#pragma once
// Mehrsprachigkeit der Display-Oberflaeche (Deutsch, Englisch, Niederlaendisch).
//
// Die deutschen Texte im Quelltext sind zugleich der Schluessel: tr("Uebersicht")
// liefert die Uebersetzung in der gewaehlten Sprache oder, wenn es keine gibt,
// den Originaltext. So bleibt der Code lesbar und eine fehlende Uebersetzung
// zeigt Deutsch statt einer leeren Stelle.
#include <stdint.h>
#include <stddef.h>

enum : uint8_t { LANG_DE = 0, LANG_EN = 1, LANG_NL = 2, LANG_COUNT = 3 };

void i18nSetLanguage(uint8_t lang);   // 0..2, unbekannt = Deutsch
uint8_t i18nLanguage();
const char* i18nName(uint8_t lang);   // Eigenname: "Deutsch", "English", "Nederlands"
const char* tr(const char* de);       // Zeiger bleibt gueltig (Tabelle im Flash)

// Nur fuer Tests: Zahl der Eintraege und Schluessel Nr. i (sortiert).
size_t i18nCount();
const char* i18nKey(size_t i);
