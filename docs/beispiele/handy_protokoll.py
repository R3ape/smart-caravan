#!/usr/bin/env python3
"""Referenz fuer das Handy-Protokoll (docs/HANDY-PROTOKOLL.md).

Der erste Teil (Rahmen, Anfragen, Antworten) ist reines Python ohne Zusatzpakete und wird mit
`python3 handy_protokoll.py selftest` geprueft. Die Pruefwerte sind dieselben wie im Hosttest des
Displays (tests/host/test_phoneproto.cpp).

Der zweite Teil spricht ueber Bluetooth mit einem echten Display und braucht `pip install bleak`:
    python3 handy_protokoll.py scan
    python3 handy_protokoll.py pair 123456            # Code vom Display, speichert den Schluessel
    python3 handy_protokoll.py get /api/telemetry     # meldet sich mit dem gespeicherten Schluessel an
    python3 handy_protokoll.py put /api/config/brightness '{"value":70}'
Diesen Teil bitte als Vorlage lesen: er ist ein Beispiel und kein fertiges Werkzeug.
"""
import asyncio
import json
import os
import sys

SERVICE = "5ca7ab20-0001-4b00-8b00-000000000001"
REQUEST = "5ca7ab20-0002-4b00-8b00-000000000001"    # App -> Display, schreiben
RESPONSE = "5ca7ab20-0003-4b00-8b00-000000000001"   # Display -> App, Benachrichtigungen
INFO = "5ca7ab20-0004-4b00-8b00-000000000001"       # lesen

START, END = 0x80, 0x40
KEYFILE = os.path.expanduser("~/.caravan-handy-key")


# ---- Rahmen ---------------------------------------------------------------------------------
def frame_data(mtu: int) -> int:
    """Nutzbytes je Rahmen bei gegebener MTU (3 Byte ATT-Kopf und 2 Byte Rahmenkopf gehen ab)."""
    n = mtu - 3 if mtu > 3 else 20
    return min(n, 244) - 2


def encode_request(req_id: int, method: str, path: str, body: bytes = b"") -> bytes:
    """Eine Anfrage als zusammenhaengende Nutzdaten (noch nicht in Rahmen geschnitten)."""
    head = f"{method} {path}".encode()
    return head + (b"\n" + body if body else b"")


def to_frames(req_id: int, payload: bytes, mtu: int):
    per = frame_data(mtu)
    out, pos = [], 0
    while True:
        chunk = payload[pos:pos + per]
        pos += len(chunk)
        flags = (START if not out else 0) | (END if pos >= len(payload) else 0)
        out.append(bytes([flags, req_id]) + chunk)
        if pos >= len(payload):
            return out


class ResponseAssembler:
    """Setzt Antwortrahmen zusammen. feed() liefert (status, body) wenn die Antwort komplett ist."""

    def __init__(self):
        self.buf, self.id = b"", None

    def feed(self, frame: bytes):
        if len(frame) < 2:
            return None
        if frame[0] & START:
            self.buf, self.id = b"", frame[1]
        elif self.id != frame[1]:
            return None
        self.buf += frame[2:]
        if frame[0] & END:
            status = (self.buf[0] << 8) | self.buf[1]
            return self.id, status, self.buf[2:]
        return None


def selftest():
    # Antwort 200 mit {"ok":true}, 8 Nutzbytes je Rahmen (MTU 13 -> frame_data = 8)
    from_display = [bytes.fromhex("800500c87b226f6b223a"), bytes.fromhex("4005747275657d")]
    a = ResponseAssembler()
    assert a.feed(from_display[0]) is None
    assert a.feed(from_display[1]) == (5, 200, b'{"ok":true}')
    assert frame_data(23) == 18 and frame_data(185) == 180 and frame_data(517) == 242
    req = encode_request(7, "GET", "/api/history?days=7")
    assert req == b"GET /api/history?days=7"
    kl = to_frames(7, b"GET /a", 7)             # MTU 7 -> 2 Nutzbytes je Rahmen
    assert frame_data(7) == 2 and kl[0][:2] == bytes([0x80, 7]) and kl[1][0] == 0
    assert [f[2:] for f in kl] == [b"GE", b"T ", b"/a"] and kl[-1][0] == END
    fr = to_frames(9, b"x" * 40, 23)            # 18 Nutzbytes je Rahmen -> 3 Rahmen
    assert [len(f) for f in fr] == [20, 20, 6] and fr[0][0] == START and fr[1][0] == 0 and fr[2][0] == END
    one = to_frames(3, b"X", 185)
    assert one == [bytes([0xC0, 3]) + b"X"]
    print("selftest: ok")


# ---- Bluetooth (bleak) ----------------------------------------------------------------------
async def _client():
    from bleak import BleakClient, BleakScanner
    dev = await BleakScanner.find_device_by_filter(
        lambda d, ad: SERVICE in [u.lower() for u in (ad.service_uuids or [])], timeout=10)
    if not dev:
        sys.exit("Kein Display mit Handy-Dienst gefunden (Bluetooth an? Display in der Naehe?)")
    return BleakClient(dev)


class Session:
    def __init__(self, client):
        self.c, self.asm, self.next_id, self.q = client, ResponseAssembler(), 1, asyncio.Queue()

    async def start(self):
        await self.c.start_notify(RESPONSE, self._on_frame)

    def _on_frame(self, _h, data: bytearray):
        r = self.asm.feed(bytes(data))
        if r:
            self.q.put_nowait(r)

    async def call(self, method, path, body=b"", timeout=15):
        rid, self.next_id = self.next_id, (self.next_id % 255) + 1     # 1..255, 0 bleibt frei
        mtu = self.c.mtu_size
        for f in to_frames(rid, encode_request(rid, method, path, body), mtu):
            await self.c.write_gatt_char(REQUEST, f, response=True)
        while True:
            got_id, status, data = await asyncio.wait_for(self.q.get(), timeout)
            if got_id == rid:
                return status, data


async def main(argv):
    cmd = argv[0] if argv else ""
    if cmd == "selftest":
        return selftest()
    if cmd == "scan":
        from bleak import BleakScanner
        for d, ad in (await BleakScanner.discover(timeout=8, return_adv=True)).values():
            if SERVICE in [u.lower() for u in (ad.service_uuids or [])]:
                print(d.address, d.name, ad.rssi)
        return
    cl = await _client()
    async with cl:
        s = Session(cl)
        await s.start()
        print("Info:", (await cl.read_gatt_char(INFO)).decode())
        if cmd == "pair":
            st, data = await s.call("POST", "/ble/pair", json.dumps({"code": argv[1]}).encode())
            print(st, data.decode())
            if st == 200:
                open(KEYFILE, "w").write(json.loads(data)["key"])
                print("Schluessel gespeichert in", KEYFILE)
            return
        key = open(KEYFILE).read().strip()
        st, data = await s.call("POST", "/ble/auth", json.dumps({"key": key}).encode())
        if st != 200:
            sys.exit(f"Anmeldung fehlgeschlagen: {st} {data.decode()}")
        method = cmd.upper()
        st, data = await s.call(method, argv[1], argv[2].encode() if len(argv) > 2 else b"")
        print(st, data.decode(errors="replace"))


if __name__ == "__main__":
    asyncio.run(main(sys.argv[1:]))
