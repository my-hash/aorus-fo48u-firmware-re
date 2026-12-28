import sys
d=open(sys.argv[1],'rb').read()
def ch(b):
    if b==0: return "'"
    if b==1: return ' '
    c=b+38
    if 97<=c<=122: return chr(c)
    c=b+42
    return chr(c) if 65<=c<=90 else '.'
base=0x10000
print('raw', d[0x1ca20:0x1ca50].hex(' '))
for a,e in ((0x1c9e0,0x1cc70),):
    seg=d[a:e]; print(''.join(ch(b) for b in seg))
# 16-bit pointers to any address in the message block, by instruction form, all code banks
lo,hi=0xCA20,0xCC70
for i in range(0,0x140000-6):
    v=d[i+1]<<8|d[i+2]
    if d[i]==0x90 and lo<=v<hi: print('MOV DPTR',hex(i),hex(v), d[i-6:i+12].hex(' '))
    if d[i]==0x7A and d[i+2]==0x79 and lo<=(d[i+1]<<8|d[i+3])<hi: print('R2/R1',hex(i),hex(d[i+1]<<8|d[i+3]),d[i-4:i+10].hex(' '))
# pointer tables: runs of big-endian words ascending in the block
import re
for i in range(0x10000,0x20000-8,1):
    w=[d[i+2*k]<<8|d[i+2*k+1] for k in range(4)]
    if all(lo<=x<hi for x in w) and w==sorted(w) and len(set(w))>2: print('table',hex(i),[hex(x) for x in w])
