Import("env")
import re
from pathlib import Path

# NimBLE-Arduino 2.5.1 legt mehrere Tabellen mit MAX_CONNECTIONS+1 Plaetzen an und greift
# mit der Verbindungsnummer des Controllers hinein. Die Nummer kann groesser sein als die
# Zahl der Verbindungen: beim Verbinden eines Handys wurde so der Speicher daneben
# ueberschrieben und das Display startete neu (LoadProhibited in ble_gap_timer).
# MAX_CONNECTIONS zu erhoehen hilft nicht (der S3-Controller erlaubt nur 10 Aktivitaeten),
# deshalb bekommen genau diese Tabellen eine feste Groesse.
PLAETZE = 16
alt = re.compile(r"^((?:extern )?(?:int|uint16_t) (?:slave_conn|g_max_(?:tx|rx)_(?:time|octets))\[)"
                 r"MYNEWT_VAL\(BLE_MAX_CONNECTIONS\) *\+ *1 *\]", re.M)
basis = Path(env.subst("$PROJECT_LIBDEPS_DIR")) / env.subst("$PIOENV") / "NimBLE-Arduino/src/nimble/nimble/host/src"

for name, anzahl in (("ble_gap.c", 5), ("ble_hs_hci_evt.c", 1)):
    datei = basis / name
    if not datei.exists():
        raise SystemExit(f"patch_nimble: {datei} fehlt")
    text = datei.read_text(encoding="utf-8")
    neu, n = alt.subn(rf"\g<1>{PLAETZE}]", text)
    if n:
        datei.write_text(neu, encoding="utf-8")
    fertig = len(re.findall(rf"(?:slave_conn|g_max_(?:tx|rx)_(?:time|octets))\[{PLAETZE}\]", neu))
    if fertig != anzahl:
        raise SystemExit(f"patch_nimble: {name} passt nicht mehr ({fertig} statt {anzahl} Tabellen)")
    print(f"patch_nimble: {name} ok ({n} geaendert)")
