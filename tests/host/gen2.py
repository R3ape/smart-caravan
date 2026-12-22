# Erzeugt Blockfolgen; PPV wird so gewaehlt, dass das Pruefsummen-Byte einen
# gewuenschten Wert bekommt (fuer die 0x0A/0x0D-Sonderfaelle).
def build(ppv):
    F=[("PID","0xA053"),("FW","159"),("SER#","HQ2102ABCDE"),("V","26201"),("I","1200"),
       ("VPV","35120"),("PPV",str(ppv)),("CS","3"),("MPPT","2"),("OR","0x00000000"),
       ("ERR","0"),("LOAD","ON"),("H19","1234"),("H20","5"),("H21","30"),
       ("H22","12"),("H23","60"),("HSDS","42")]
    body=b"".join(b"\r\n"+k.encode()+b"\t"+v.encode() for k,v in F)+b"\r\nChecksum\t"
    cs=(256-(sum(body)%256))%256
    return body+bytes([cs]), cs, ppv

def find(target):
    for ppv in range(0, 4000):
        b,cs,_=build(ppv)
        if cs==target: return b,cs,ppv
    raise SystemExit("nicht gefunden fuer 0x%02X"%target)

parts=[]; notes=[]
b,cs,ppv=build(32);          parts.append(b); notes.append(("normal", cs, ppv, True))
b,cs,ppv=find(0x0A);         parts.append(b); notes.append(("CS-Byte 0x0A (LF)", cs, ppv, True))
b,cs,ppv=find(0x0D);         parts.append(b); notes.append(("CS-Byte 0x0D (CR)", cs, ppv, True))
b,cs,ppv=build(77); b=bytearray(b); b[30]^=0x01; parts.append(bytes(b)); notes.append(("beschaedigt", cs, ppv, False))
b,cs,ppv=build(123);         parts.append(b); notes.append(("normal nach Fehler", cs, ppv, True))
stream=b"".join(parts)
print("// Bloecke:")
for n,cs,ppv,ok in notes: print("//   %-22s CS=0x%02X PPV=%-4d erwartet_gueltig=%s"%(n,cs,ppv,ok))
print("static const int EXPECT_VALID_PPV[] = {%s};"%", ".join(str(ppv) for n,cs,ppv,ok in notes if ok))
print("static const unsigned char VEDIRECT_STREAM2[] = {")
for i in range(0,len(stream),16):
    print("  "+", ".join("0x%02X"%x for x in stream[i:i+16])+",")
print("};")
