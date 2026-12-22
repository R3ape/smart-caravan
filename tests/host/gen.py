# Erzeugt echte VE.Direct-Bloecke: Summe ALLER Blockbytes inkl. Checksum-Byte == 0 (mod 256).
def block(fields):
    body = b"".join(b"\r\n" + k.encode() + b"\t" + v.encode() for k, v in fields)
    body += b"\r\nChecksum\t"
    cs = (256 - (sum(body) % 256)) % 256
    return body + bytes([cs]), cs

F = [("PID","0xA053"),("FW","159"),("SER#","HQ2102ABCDE"),("V","26201"),("I","1200"),
     ("VPV","35120"),("PPV","32"),("CS","3"),("MPPT","2"),("OR","0x00000000"),
     ("ERR","0"),("LOAD","ON"),("H19","1234"),("H20","5"),("H21","30"),
     ("H22","12"),("H23","60"),("HSDS","42")]
b, cs = block(F)
print("// Block-Laenge %d, Checksum-Byte 0x%02X, Summe mod 256 = %d" % (len(b), cs, sum(b)%256))
stream = b * 3
print("static const unsigned char VEDIRECT_STREAM[] = {")
for i in range(0, len(stream), 16):
    print("  " + ", ".join("0x%02X" % x for x in stream[i:i+16]) + ",")
print("};")
