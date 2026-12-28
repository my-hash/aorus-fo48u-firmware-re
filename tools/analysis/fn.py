import sys; sys.path.insert(0,sys.argv[1])
from d51 import one
d=open(sys.argv[2],'rb').read(); depth=int(sys.argv[3])
def far(a):
    if a<0x5300 and d[a]==0x90 and d[a+3]==2:
        t=(d[a+4]<<8|d[a+5])-0xb70
        if t%0x13==0 and 0<=t//0x13<20: return (t//0x13,d[a+1]<<8|d[a+2])
q=[]; seen=set()
for x in sys.argv[4:]:
    b,a=x.split(':'); a=int(a,16); q.append((*(far(a) or (int(b,16),a)),0))
while q:
    b,a,dep=q.pop(0)
    if (b,a) in seen or dep>depth: continue
    seen.add((b,a)); k=d[b*65536:(b+1)*65536]; print('-- fn %X:%04X'%(b,a)); pc=end=a; row=[]
    while pc<a+0x200:
        nx,t,tg,op=one(k,pc); f=far(tg) if tg and op in('LCALL','LJMP','ACALL') else None
        row.append('%04X %s%s'%(pc,t,' =%X:%04X'%f if f else ''))
        if op in('LCALL','ACALL','LJMP') and tg:
            if f: q.append((*f,dep+1))
            elif tg>=0x5300 : q.append((b,tg,dep+1))
        if op in('SJMP','JC','JNC','JZ','JNZ','JB','JNB','JBC','DJNZ','CJNE') and tg and tg<a+0x200: end=max(end,tg)
        if op in('RET','RETI','LJMP','SJMP') and nx>end: break
        pc=nx
    for i in range(0,len(row),5): print('  '+' | '.join('%-24s'%x for x in row[i:i+5]))
