#!/usr/bin/env python3
"""Erzeugt src/I18nData.inc aus i18n/ui_part*.py (und i18n/web.py fuer die Weboberflaeche).

Aufruf: python3 tools/make_i18n.py       (im Ordner display-esp-next)
Die .inc wird eingecheckt, damit der Bau kein Python braucht. Die Schluessel sind die
deutschen Originaltexte; die Tabelle wird nach den Bytes des Schluessels sortiert, damit
die Suche zur Laufzeit per Binaersuche (strcmp) arbeiten kann.
"""
import importlib.util, pathlib, sys

ROOT = pathlib.Path(__file__).resolve().parents[1]

def laden(name):
    spec = importlib.util.spec_from_file_location(name, ROOT / "i18n" / (name + ".py"))
    mod = importlib.util.module_from_spec(spec); spec.loader.exec_module(mod)
    return mod

def c(s):
    out = []
    for b in s.encode("utf-8"):
        ch = chr(b)
        if ch == '"': out.append('\\"')
        elif ch == "\\": out.append("\\\\")
        elif ch == "\n": out.append("\\n")
        elif 32 <= b < 127: out.append(ch)
        else: out.append("\\%03o" % b)
    return '"' + "".join(out) + '"'

def eintraege(prefix, listen):
    tabelle = {}
    for modname, attr in listen:
        for de, en, nl in getattr(laden(modname), attr):
            alt = tabelle.get(de)
            if alt and alt != (en, nl):
                print(f"Hinweis: abweichende Doppelung fuer {de[:50]!r} - spaetere gewinnt", file=sys.stderr)
            tabelle[de] = (en, nl)
    return tabelle

def pruefe_platzhalter(tabelle):
    import re
    fehler = 0
    pat = re.compile(r'%(?:%|[-+ #0]*\d*(?:\.\d+)?(?:hh|h|ll|l|z)?[diuxXfsc])')
    for de, (en, nl) in tabelle.items():
        a = [m for m in pat.findall(de) if m != "%%"]
        for sprache, text in (("en", en), ("nl", nl)):
            b = [m for m in pat.findall(text) if m != "%%"]
            if a != b:
                fehler += 1
                print(f"FEHLER Platzhalter ({sprache}): {de[:60]!r} -> {a} vs {b}", file=sys.stderr)
    return fehler

def main():
    ui = eintraege("ui", [("ui_part1", "T1"), ("ui_part2", "T2"), ("ui_part3", "T3")])
    if pruefe_platzhalter(ui):
        sys.exit(1)
    zeilen = ["// ERZEUGT von tools/make_i18n.py - nicht von Hand aendern.",
              f"// {len(ui)} Eintraege, sortiert nach den Bytes des deutschen Schluessels."]
    for de in sorted(ui, key=lambda s: s.encode("utf-8")):
        en, nl = ui[de]
        zeilen.append(f"  {{{c(de)}, {c(en)}, {c(nl)}}},")
    (ROOT / "src" / "I18nData.inc").write_text("\n".join(zeilen) + "\n", encoding="utf-8")
    print(f"I18nData.inc: {len(ui)} Eintraege")

    web = laden("web")
    wd = {}
    for de, en, nl in web.WEB: wd[de] = (en, nl)
    wz = ["// ERZEUGT von tools/make_i18n.py - nicht von Hand aendern.",
          f"// Weboberflaeche: {len(wd)} Texte, {len(web.FRAG)} Bruchstuecke.",
          "static const char* const kWebDict[][3] = {"]
    for de, (en, nl) in wd.items():
        wz.append(f"  {{{c(de)}, {c(en)}, {c(nl)}}},")
    wz.append("};")
    wz.append("static const char* const kWebFrag[][3] = {")
    for de, en, nl in web.FRAG:
        wz.append(f"  {{{c(de)}, {c(en)}, {c(nl)}}},")
    wz.append("};")
    (ROOT / "src" / "WebI18nData.inc").write_text("\n".join(wz) + "\n", encoding="utf-8")
    print(f"WebI18nData.inc: {len(wd)} Texte")

if __name__ == "__main__":
    main()
