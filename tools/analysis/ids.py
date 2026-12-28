import sys
d=open(sys.argv[1],'rb').read()
def code(i): return i<0x140000 and (i<0x10000 or (i&0xffff)>=0x52ca)
for v in range(0x115,0x120):
    lo=v&255
    pats={'R6/R7':bytes([0x7e,1,0x7f,lo]),'R7/R6':bytes([0x7f,lo,0x7e,1]),'R4/R5':bytes([0x7c,1,0x7d,lo]),'R5/R4':bytes([0x7d,lo,0x7c,1]),'R2/R3':bytes([0x7a,1,0x7b,lo]),'R3/R2':bytes([0x7b,lo,0x7a,1]),
     'movx16':bytes([0x74,1,0xf0,0xa3,0x74,lo,0xf0]),'movx16b':bytes([0x74,1,0xf0,0xa3,0x74,lo])}
    for n,p in pats.items():
        i=-1
        while (i:=d.find(p,i+1))>=0:
            if code(i) and not(n=='movx16b' and d[i+6]==0xf0): print(f'{v:03X} {n:8} {i>>16:X}:{i&0xffff:04X}  {d[max(0,i-10):i+16].hex(" ")}')
print('--- word 01xx in tables (3+ neighbouring message ids)')
for i in range(0x52ca,0x140000-8):
    if d[i]==1 and d[i+2]==1 and d[i+4]==1 and all(0x15<=d[i+k]<=0x1f for k in(1,3,5)): print(hex(i),d[i-8:i+14].hex(' '))
