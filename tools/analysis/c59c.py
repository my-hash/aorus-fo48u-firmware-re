import sys
d=open(sys.argv[1],'rb').read()
code=lambda i: i<0x10000 or (i<0x140000 and (i&0xffff)>=0x52ca)
from collections import Counter
print('== low-byte stores of panel message ids: A3 74 id F0')
for v in range(0x15,0x1f):
    p=bytes([0xa3,0x74,v,0xf0]); i=-1
    while (i:=d.find(p,i+1))>=0:
        if code(i): print(f'1{v:02X} {i>>16:X}:{i&0xffff:04X}  {d[max(0,i-14):i+18].hex(" ")}')
print('== calls to 1852 per bank'); C=Counter()
i=-1
while (i:=d.find(b'\x12\x18\x52',i+1))>=0:
    if code(i): C[i>>16]+=1
print({hex(k):v for k,v in sorted(C.items())}); print('stub 1852',d[0x1852:0x1858].hex(' '))
