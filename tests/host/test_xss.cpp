#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
struct String : std::string {
  String(){} String(const char* s):std::string(s){}
  void reserve(size_t n){ std::string::reserve(n); }
  unsigned length() const { return (unsigned)size(); }
  String& operator+=(char c){ std::string::operator+=(c); return *this; }
};
String sanitizeDeviceName(const char* raw) {
#include "sanitize.inc"
}
struct T { const char* name; const char* in; };
int main(){
  const T tests[] = {
    {"Anfuehrungszeichen",      "Netz\"quote"},
    {"Apostroph",               "Netz'quote"},
    {"Backslash",               "Netz\\pfad"},
    {"CR/LF",                   "Zeile1\r\nZeile2"},
    {"Tab + NUL-nah",           "a\tb\x01\x02c"},
    {"<script>",                "<script>alert(1)</script>"},
    {"img onerror",             "<img src=x onerror=alert(1)>"},
    {"HTML-Entity",             "&lt;b&gt;fett&amp;"},
    {"Unicode (gueltig)",       "Wohnwagen \xC3\xA4\xC3\xB6\xC3\xBC \xE2\x9A\xA1"},
    {"Emoji (4 Byte)",          "Van \xF0\x9F\x9A\x90"},
    {"UTF-8 abgeschnitten",     "Wohnwag\xC3"},
    {"UTF-8 ungueltig",         "A\xFF\xFE B"},
    {"Fortsetzung ohne Start",  "\x80\x80 Netz"},
    {"maximale Laenge (32)",    "0123456789012345678901234567890123456789"},
    {"leer",                    ""},
  };
  printf("%-24s | %-34s | %s\n","FALL","EINGABE (escaped)","ERGEBNIS");
  printf("-------------------------+------------------------------------+------------------\n");
  int fehler=0;
  for (const auto& t : tests) {
    String out = sanitizeDeviceName(t.in);
    // Eingabe darstellbar machen
    std::string vis;
    for (unsigned char c : std::string(t.in))
      { char b[8]; if(c<0x20||c>=0x7F){snprintf(b,8,"\\x%02X",c);vis+=b;} else vis+=(char)c; }
    if (vis.size()>34) vis=vis.substr(0,31)+"...";
    // Pruefungen
    bool ok = true;
    if (out.length() > 32) { ok=false; printf("!! zu lang\n"); }
    for (unsigned char c : (std::string&)out) if (c<0x20||c==0x7F) { ok=false; printf("!! Steuerzeichen durchgelassen\n"); break; }
    // UTF-8-Wohlgeformtheit der Ausgabe pruefen
    { const unsigned char* p=(const unsigned char*)out.c_str(); size_t i=0,n=out.length();
      while(i<n){ unsigned char c=p[i]; size_t need = c<0x80?0:((c&0xE0)==0xC0?1:((c&0xF0)==0xE0?2:((c&0xF8)==0xF0?3:99)));
        if(need==99){ok=false;break;} if(i+need>=n+ (need?0:1) && need){ok=false;break;}
        for(size_t k=1;k<=need;++k) if((p[i+k]&0xC0)!=0x80){ok=false;break;}
        i+=need+1; } }
    if(!ok) ++fehler;
    printf("%-24s | %-34s | \"%s\"%s\n", t.name, vis.c_str(), out.c_str(), ok?"":"   <<< FEHLER");
  }
  printf("\n%s (%d Fehler)\n", fehler?"FAIL":"PASS", fehler);
  return fehler?1:0;
}
