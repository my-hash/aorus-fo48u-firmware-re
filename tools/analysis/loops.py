# short backward loops with no visible bound: no DJNZ, INC, DEC, ADD, SUBB, no RET or forward exit out of the body
import sys; sys.path.insert(0,sys.argv[1])
from d51 import one
from dl import far
def scan(d,span=0x40):
    out=[]
    for b in range(0x14):
        k=d[b<<16:(b+1)<<16]; lo=0 if b==0 else 0x52cb
        for j in range(lo,0xfffa):
            q,t,tg,op=one(k,j)
            if op not in('JZ','JNZ','JB','JNB','JC','JNC','CJNE','SJMP') or not tg or not (0<=j-tg<=span) or tg<lo: continue
            p=tg; r=[]; ok=True; n=0; ex=False
            while p<j:
                p2,u,tt,o=one(k,p); r.append(u+(far(tt) if tt and o=='LCALL' else ''))
                if o in('DB','RET','RETI','LJMP','AJMP') : ok=False
                if o=='DJNZ' or (o in('INC','DEC','ADD','ADDC','SUBB') and u!='INC DPTR'): n+=1
                if tt and o in('JZ','JNZ','JB','JNB','JC','JNC','CJNE') and not tg<=tt<=j: ex=True
                p=p2
            if ok and p==j and not n and r and any('DPTR' in x or 'CALL' in x or 'MOV A' in x for x in r): out.append((b,tg,j,ex,' | '.join(r+[t])))
    return out
if __name__=='__main__':
    # positive control: MOV DPTR,#1234 / MOVX A,@DPTR / JNB E0,back must be found
    c=bytearray(b'\xff'*0x140000); c[0x30000+0x6000:0x30000+0x6007]=b'\x90\x12\x34\xe0\x30\xe0\xf9'
    hit=[x for x in scan(bytes(c)) if x[:2]==(3,0x6000)]; assert hit,'control loop not found'
    print('control ok:',hit[0][4])
    o=scan(open(sys.argv[2],'rb').read()); print(len(o),'loops;',sum(not x[3] for x in o),'with one exit')
    for b,s,j,ex,t in o:
        if not ex: print(f'{b:X}:{s:04X}-{j:04X} {t[:170]}')
