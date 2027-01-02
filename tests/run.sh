#!/bin/bash
# Alle Hosttests bauen und ausfuehren. Rueckgabe != 0, wenn einer fehlschlaegt.
# Die Pruefkandidaten werden bei jedem Lauf FRISCH aus dem Quelltext extrahiert -
# aendert sich der Code, aendert sich der Test automatisch mit.
set -uo pipefail
cd "$(dirname "$0")/.."
OUT=$(mktemp -d); FEHLER=0

python3 - "$OUT" <<'PY'
import re, sys, pathlib
out = pathlib.Path(sys.argv[1])
def hol(datei, muster, ziel):
    s = pathlib.Path(datei).read_text(encoding="utf-8")
    m = re.search(muster, s, re.S)
    if not m:
        sys.exit(f"FEHLER: '{muster[:40]}...' nicht in {datei} gefunden - Test waere wertlos")
    (out / ziel).write_text(m.group(1))

hol("display-esp-next/src/main.cpp", r'bool needsAuth\(const String& uri\) \{(.*?)\n\}', "needsauth.inc")
hol("display-esp-next/src/main.cpp", r'bool originAllowed\(const char\* origin, const char\* apIp\) \{(.*?)\n\}', "origin.inc")
hol("display-esp-next/src/main.cpp", r'String sanitizeDeviceName\(const char\* raw\) \{(.*?)\n\}', "sanitize.inc")

s = pathlib.Path("display-esp-next/src/main.cpp").read_text(encoding="utf-8")
routen = sorted(set(re.findall(r'server\.on\("([^"]+)"', s)))
if not routen: sys.exit("FEHLER: keine Routen gefunden")
(out / "routes.inc").write_text("static const char* ROUTES[] = {" + ", ".join('"%s"' % r for r in routen) + "};")

a = pathlib.Path("sensor-esp/src/App.cpp").read_text(encoding="utf-8")
i, j = a.index("int hexNibble(char c) {"), a.index("void macToString")
(out / "mac.inc").write_text(a[i:j])

w = pathlib.Path("sensor-esp/src/WaterTank.cpp").read_text(encoding="utf-8")
d = pathlib.Path("sensor-esp/src/I2cSensors.cpp").read_text(encoding="utf-8")
mw = re.search(r'bool WaterTank::calibrationValid\(([^)]*)\) \{(.*?)\n\}', w, re.S)
md = re.search(r'bool I2cSensors::dimensionsValid\(([^)]*)\) \{(.*?)\n\}', d, re.S)
(out / "cal.inc").write_text("bool calibrationValid(%s) {%s\n}\nbool dimensionsValid(%s) {%s\n}\n"
                             % (mw.group(1), mw.group(2), md.group(1), md.group(2)))
b = pathlib.Path("sensor-esp/src/JbdBms.cpp").read_text(encoding="utf-8")
m = re.search(r'bool JbdBms::wantsScan\(\) const \{(.*?)\n\}', b, re.S)
if not m: sys.exit("FEHLER: JbdBms::wantsScan nicht gefunden - Test waere wertlos")
(out / "wantsscan.inc").write_text(m.group(1))

m = re.search(r'bool App::passiveScanNeeded\(\) const \{(.*?)\n\}', a, re.S)
if not m: sys.exit("FEHLER: App::passiveScanNeeded nicht gefunden - Test waere wertlos")
(out / "scanneed.inc").write_text(m.group(1))

print(f"  {len(routen)} Routen extrahiert")
PY
[ $? -ne 0 ] && exit 1

lauf() {   # $1 Name, danach zusaetzliche Flags/Quellen
  local n="$1"; shift
  clang++ -std=c++17 -I "$OUT" -I tests/host -I tests/host/shim -I display-esp-next/include \
          -o "$OUT/$n" "tests/host/$n.cpp" "$@" 2>"$OUT/$n.err" || {
    echo "  [BUILD-FEHLER] $n"; head -4 "$OUT/$n.err"; FEHLER=1; return; }
  if "$OUT/$n" > "$OUT/$n.out" 2>&1; then echo "  [PASS] $n"
  else echo "  [FAIL] $n"; tail -6 "$OUT/$n.out"; FEHLER=1; fi
}

echo "Hosttests:"
lauf test_xss
lauf test_mac
lauf test_access
lauf test_origin
lauf test_cal
lauf test_csv
lauf test_shore
lauf test_hist
lauf test_scan
lauf test_feuchte
lauf test_warnungen
lauf test_checkliste
lauf test_ir
lauf test_testmodus
lauf test_innen
lauf test_wetter
lauf test_achse
lauf test_ladeautomatik
lauf test_klimaauto
lauf test_level_learning -I sensor-esp/include
lauf test_mopeka -I sensor-esp/include
lauf test_jbdauth -I sensor-esp/include
lauf test_solarstate -I sensor-esp/include
lauf test_ds18slots -I sensor-esp/include
lauf test_co2 -I sensor-esp/include
lauf test_solarphase -I display-esp-next/include
lauf test_senso4s -I sensor-esp/include
lauf test_wasserpaket -I sensor-esp/include
lauf test_lagerechnung -I sensor-esp/include
lauf test_gasverbrauch -I display-esp-next/include
lauf test_gasprofil -I display-esp-next/include
lauf test_gasbericht -I display-esp-next/include
lauf test_drehung -I display-esp-next/include
lauf test_pairing -I sensor-esp/include
lauf test_sonnenstand -I display-esp-next/include
lauf test_appassword -I display-esp-next/include
lauf test_historyparse -I display-esp-next/include
lauf test_ota_transfer -I display-esp-next/include
lauf test_verbrauch -I display-esp-next/include
lauf test_otabundle -I display-esp-next/include
lauf test_phoneproto -I display-esp-next/include
lauf test_bmsdiag -I sensor-esp/include -I display-esp-next/include display-esp-next/src/I18n.cpp -I display-esp-next/src
lauf test_i18n -I display-esp-next/include display-esp-next/src/I18n.cpp -I display-esp-next/src
lauf test_a07 -fsanitize=address -g
lauf test_pos -fsanitize=address -g
lauf test_a14 -fsanitize=address -g
lauf test_a03          display-esp-next/src/SystemStatus.cpp
lauf test_a03_healthy  display-esp-next/src/SystemStatus.cpp
lauf test_plausibel    display-esp-next/src/SystemStatus.cpp

# VE.Direct: die protokollkonformen Bloecke werden bei jedem Lauf neu erzeugt
# und gegen die ECHTE VeDirect.cpp gefahren (Dauerregression zu Befund A06).
python3 tests/host/gen.py  > "$OUT/stream.h"
python3 tests/host/gen2.py > "$OUT/stream2.h"
lauf_ve() {
  local n="$1" q="$2"
  clang++ -std=c++17 -Dprivate=public -I "$OUT" -I tests/host/ve_shim \
          -I sensor-esp/include -o "$OUT/$n" "tests/host/$q" \
          sensor-esp/src/VeDirect.cpp 2>"$OUT/$n.err" || {
    echo "  [BUILD-FEHLER] $n"; head -4 "$OUT/$n.err"; FEHLER=1; return; }
  if "$OUT/$n" > "$OUT/$n.out" 2>&1; then echo "  [PASS] $n"
  else echo "  [FAIL] $n"; tail -6 "$OUT/$n.out"; FEHLER=1; fi
}
lauf_ve test_vedirect      main.cpp
lauf_ve test_vedirect_cs   main2.cpp

echo "Gemeinsame Dateien (muessen in beiden Projekten gleich sein):"
for f in BleLink.h MopekaDecode.h Senso4sDecode.h; do
  if cmp -s "sensor-esp/include/$f" "display-esp-next/include/$f"; then echo "  [PASS] $f gleich"
  else echo "  [FAIL] $f unterscheidet sich zwischen sensor-esp und display-esp-next"; FEHLER=1; fi
done

echo
if [ $FEHLER -eq 0 ]; then echo "ALLE TESTS BESTANDEN"; else echo "MINDESTENS EIN TEST FEHLGESCHLAGEN"; fi
exit $FEHLER
