# every "MOV DPTR,#addr" in code banks, with a short disassembly after it
import sys; sys.path.insert(0,sys.argv[1])
from d51 import one
d=open(sys.argv[2],'rb').read()
for w in sys.argv[3:]:
    v=int(w,16); print('== XDATA',w); i=-1; seen=set()
    while (i:=d.find(bytes([0x90,v>>8,v&255]),i+1))>=0:
        b,a=i>>16,i&0xffff
        if b>0x13 or (a<0x52ca and b>0): continue
        k=d[b<<16:(b+1)<<16]; p=a; r=[]
        for _ in range(7):
            p,t,_,_2=one(k,p); r.append(t)
        print(f'  {b:X}:{a:04X}',' | '.join(r))
