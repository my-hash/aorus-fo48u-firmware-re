import sys,re
d=open(sys.argv[1],'rb').read()
print("--utf16"); 
for m in re.finditer(rb"(?:[\x20-\x7e]\x00){3,}",d): print(hex(m.start()),m.group().decode('utf-16le')[:160])
print("--names")
print(sorted({m.group().decode() for m in re.finditer(rb"[A-Za-z_][\w.]{4,}",d) if re.search(rb"HID|Flash|Update|vid|pid|Bank|Verify|Version|Check|Reset|I2C|Model",m.group(),re.I)}))
print("--ldc.i4 constants 0x0400-0xffff")
import collections
c=collections.Counter()
for m in re.finditer(rb"\x20(..)\x00\x00",d,re.S):
    c[int.from_bytes(m.group(1),'little')]+=1
print([(hex(k),v) for k,v in sorted(c.items()) if k>=0x400])
