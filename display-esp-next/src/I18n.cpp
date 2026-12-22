#include "I18n.h"
#include <stdlib.h>
#include <string.h>

namespace {
struct Entry { const char* de; const char* en; const char* nl; };
// Nach den Bytes von 'de' sortiert (erzeugt von tools/make_i18n.py).
const Entry kTable[] = {
#include "I18nData.inc"
};
constexpr size_t kCount = sizeof(kTable) / sizeof(kTable[0]);
uint8_t g_lang = LANG_DE;
}  // namespace

void i18nSetLanguage(uint8_t lang) { g_lang = lang < LANG_COUNT ? lang : LANG_DE; }
uint8_t i18nLanguage() { return g_lang; }

const char* i18nName(uint8_t lang) {
  static const char* const kNames[LANG_COUNT] = {"Deutsch", "English", "Nederlands"};
  return lang < LANG_COUNT ? kNames[lang] : kNames[0];
}

const char* tr(const char* de) {
  if (g_lang == LANG_DE || !de || !de[0]) return de;
  size_t lo = 0, hi = kCount;
  while (lo < hi) {
    const size_t mid = (lo + hi) / 2;
    const int cmp = strcmp(de, kTable[mid].de);
    if (cmp == 0) {
      const char* t = g_lang == LANG_EN ? kTable[mid].en : kTable[mid].nl;
      return t && t[0] ? t : de;
    }
    if (cmp < 0) hi = mid; else lo = mid + 1;
  }
  return de;   // keine Uebersetzung: Originaltext
}

size_t i18nCount() { return kCount; }
const char* i18nKey(size_t i) { return i < kCount ? kTable[i].de : nullptr; }
