# call graph from given roots by following real control flow, then intersect with unbounded loops
import sys; sys.path.insert(0,sys.argv[1])
from d51 import one
from dl import far
from loops import scan
d=open(sys.argv[2],'rb').read()
def key(b,a): return (0 if a<0x52cb else b,a)
def fn(b,a):
    k=d[b<<16:(b+1)<<16]; todo=[a]; seen=set(); calls=set()
    while todo:
        p=todo.pop()
        while p not in seen and p<0xfffd:
            seen.add(p); q,t,tg,op=one(k,p)
            if op=='DB': break
            f=far(tg) if tg is not None and op in('LCALL','LJMP','ACALL','AJMP') else ''
            if op in('LCALL','ACALL'):
                if f: x,y=f[1:].split(':'); calls.add((int(x,16),int(y,16)))
                else: calls.add(key(b,tg))
            elif op in('LJMP','AJMP','SJMP'):
                if f: x,y=f[1:].split(':'); calls.add((int(x,16),int(y,16))); break
                p=tg; continue
            elif tg is not None: todo.append(tg)
            if op in('RET','RETI','JMP'): break
            p=q
    return seen,calls
L=scan(d); print('loops in image',len(L))
for root in sys.argv[3:]:
    n,r=root.split('='); b,a=(int(v,16) for v in r.split(':')); par={(b,a):None}; q=[(b,a)]; own={}
    while q:
        c=q.pop(0); s,cs=fn(*c)
        for i in s: own.setdefault(key(c[0],i),c)
        for x in cs:
            if x not in par: par[x]=c; q.append(x)
    hit=[l for l in L if key(l[0],l[1]) in own and key(l[0],l[2]) in own]
    print(f'== {n} {r}: {len(par)} routines, {len(hit)} loops')
    for b2,s2,j,ex,t in hit:
        c=own[key(b2,s2)]; path=[]
        while c: path.append('%X:%04X'%c); c=par[c]
        print(f"  {b2:X}:{s2:04X}-{j:04X} exits={'2+' if ex else '1'} depth={len(path)} via {' < '.join(path[:5])}\n      {t[:200]}")
