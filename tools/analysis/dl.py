# range disassembly with far-call names: dl.py SCRIPTS IMG BANK:START-END ...
import sys; sys.path.insert(0,sys.argv[1])
from d51 import one
d=open(sys.argv[2],'rb').read()
def far(a):
    if a<0x5300 and d[a]==0x90 and d[a+3]==2:
        t=(d[a+4]<<8|d[a+5])-0xb70
        if t%0x13==0 and 0<=t//0x13<20: return '=%X:%04X'%(t//0x13,d[a+1]<<8|d[a+2])
    return ''
if __name__=='__main__':
    for r in sys.argv[3:]:
        b,x=r.split(':'); s,e=(int(v,16) for v in x.split('-')); b=int(b,16); k=d[b<<16:(b+1)<<16]; p=s; row=[]; print('==',r)
        while p<e:
            q,t,tg,op=one(k,p); row.append('%04X %s%s'%(p,t,far(tg) if tg and op in('LCALL','LJMP') else '')); p=q
        for i in range(0,len(row),5): print('  '+' | '.join('%-28s'%z for z in row[i:i+5]))
