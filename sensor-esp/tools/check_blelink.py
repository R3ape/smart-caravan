Import("env")
import hashlib
from pathlib import Path

# BLE-Vertrag und OTA-Pruefschluessel liegen absichtlich in beiden Projekten.
# Laufen die Kopien auseinander, koennen Rohstrukturen falsch interpretiert
# oder gueltig signierte Updates auf einem Geraet abgelehnt werden.
projekt = Path(env.subst("$PROJECT_DIR"))
for name in ("BleLink.h", "OtaFormat.h", "OtaPublicKey.h"):
    eigen = projekt / "include" / name
    partner_kandidaten = [
        projekt.parent / "sensor-esp" / "include" / name,
        projekt.parent / "display-esp-next" / "include" / name,
    ]
    partner = next((p for p in partner_kandidaten if p.exists() and p != eigen), None)
    if partner is None:
        print(f"{name}-Abgleich: Gegenstueck nicht gefunden - uebersprungen")
        continue
    a = hashlib.sha256(eigen.read_bytes()).hexdigest()
    b = hashlib.sha256(partner.read_bytes()).hexdigest()
    if a != b:
        raise SystemExit(f"{name} weicht ab: {eigen} / {partner}")
    print(f"{name}-Abgleich ok (sha256 {a[:16]}...)")
