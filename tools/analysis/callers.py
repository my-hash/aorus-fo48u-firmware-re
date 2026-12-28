import sys
sys.path.insert(0,sys.argv[2])
import d51
d=open(sys.argv[1],'rb').read()
code=lambda i: i<0x10000 or (i<0x140000 and (i&0xffff)>=0x52ca)
# entry: bank 1 stores params to C6B8
i=0x152ca; ent=[]
while (i:=d.find(b'\x90\xc6\xb8',i+1))>=0 and i<0x20000:
    print('C6B8 at',hex(i),d[i-12:i+16].hex(' ')); ent.append(i)
# all cross-bank stubs into bank 1: MOV DPTR,#t; LJMP 0B70+0x13
stubs={}
for p in range(0,0x52c0):
    if d[p]==0x90 and d[p+3]==2:
        t=d[p+4]<<8|d[p+5]
        if (t-0xb70)%0x13==0 and 0<=(t-0xb70)//0x13<20: stubs[p]=((t-0xb70)//0x13,d[p+1]<<8|d[p+2])
near=[(p,b,a) for p,(b,a) in stubs.items() if b==1 and any((e&0xffff)-0x40<=a<=(e&0xffff) for e in ent)]
print('stubs near',[(hex(p),b,hex(a)) for p,b,a in near])
for p,b,a in near:
    j=-1; n=0
    while (j:=d.find(bytes([0x12,p>>8,p&255]),j+1))>=0:
        if code(j) and n<400: n+=1
    print(hex(p),'callers',n)
print('== computed ids: ADD A,#15..1E ... ADDC A,#01')
for i in range(0,0x140000-8):
    if code(i) and d[i]==0x24 and 0x14<=d[i+1]<=0x1e and b'\x34\x01' in d[i+2:i+8]: print(f'{i>>16:X}:{i&0xffff:04X}',d[i-14:i+16].hex(' '))
