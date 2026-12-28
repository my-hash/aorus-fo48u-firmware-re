# minimal ECMA-335 reader: dump IL of methods that call the RTK/flash P/Invokes
import sys,struct
d=open(sys.argv[1],'rb').read(); U=lambda f,o:struct.unpack_from('<'+f,d,o)
pe=U('I',0x3c)[0]; ns,=U('H',pe+6); osz,=U('H',pe+20); mag,=U('H',pe+24)
dd=pe+24+(96 if mag==0x10b else 112); secs=[U('IIII',pe+24+osz+40*i+8) for i in range(ns)]
def off(r):
    for vs,va,rs,ro in secs:
        if va<=r<va+max(vs,rs): return r-va+ro
cli=off(U('I',dd+14*8)[0]); md=off(U('I',cli+8)[0]); vl,=U('I',md+12); p=md+16+vl; n,=U('H',p+2); p+=4; st={}
for _ in range(n):
    o,s=U('II',p); e=d.index(b'\0',p+8); st[d[p+8:e].decode()]=md+o; p=p+8+((e-p-8)//4+1)*4
T=st['#~']; hs=d[T+6]; valid,=U('Q',T+8); rows={}; p=T+24
for i in range(64):
    if valid>>i&1: rows[i],=U('I',p); p+=4
S=4 if hs&1 else 2; G=4 if hs&2 else 2; B=4 if hs&4 else 2
R=lambda t:4 if rows.get(t,0)>65535 else 2
def C(b,*t): return 4 if max(rows.get(x,0) for x in t)>=(1<<(16-b)) else 2
tdr=C(2,2,1,27); mrp=C(3,2,1,26,6,27); hc=C(2,4,8); 
sz={0:2+S+3*G,1:C(2,0,26,35,1)+2*S,2:4+2*S+tdr+R(4)+R(6),4:2+S+B,6:8+S+B+R(8),8:4+S,9:R(2)+tdr,10:mrp+S+B,11:2+hc+B,12:C(5,6,4,1,2,8,9,10,0,14,23,20,17,26,27,32,35,38,39,40)+C(3,6,10)+B,13:C(1,4,8)+B,14:2+C(2,2,6,32)+B,15:6+R(2),16:4+R(4),17:B,18:R(2)+R(20),20:2+S+tdr,21:R(2)+R(23),23:2+S+B,24:2+R(6)+C(1,20,23),25:R(2)+2*C(1,6,10),26:S,27:B,28:2+C(1,4,6)+S+R(26)}
pos={}
for i in sorted(rows):
    pos[i]=p
    if i not in sz: break
    p+=sz[i]*rows[i]
rd=lambda o,w:U('I' if w==4 else 'H',o)[0]
name=lambda o:d[st['#Strings']+o:d.index(b'\0',st['#Strings']+o)].decode()
M=[(U('I',pos[6]+sz[6]*i)[0],name(rd(pos[6]+sz[6]*i+8,S))) for i in range(rows[6])]
F=[name(rd(pos[4]+sz[4]*i+2,S)) for i in range(rows[4])]
MR=[name(rd(pos[10]+sz[10]*i+mrp,S)) for i in range(rows[10])]
def us(t):
    o=st['#US']+(t&0xffffff); l=d[o]; o+=1
    if l&0x80: l=(l&0x3f)<<8|d[o]; o+=1
    return d[o:o+l-1].decode('utf-16le','replace')
def tok(t):
    k,i=t>>24,(t&0xffffff)-1
    try: return {6:lambda:M[i][1],4:lambda:F[i],10:lambda:MR[i],0x70:lambda:repr(us(t))}[k]()
    except Exception: return hex(t)
one={0:'nop',2:'ldarg0',3:'ldarg1',4:'ldarg2',5:'ldarg3',0x14:'ldnull',0x25:'dup',0x26:'pop',0x2a:'ret',0x58:'add',0x59:'sub',0x5a:'mul',0x5b:'div',0x5f:'and',0x60:'or',0x62:'shl',0x63:'shr',0x67:'conv.i1',0x68:'conv.i2',0x69:'conv.i4',0xd1:'conv.u2',0xd2:'conv.u1',0x8e:'ldlen',0x90:'ldelem.i1',0x91:'ldelem.u1',0x9c:'stelem.i1',0x9a:'ldelem.ref',0xa2:'stelem.ref'}
one.update({6+i:f'ldloc{i}' for i in range(4)}); one.update({10+i:f'stloc{i}' for i in range(4)}); one.update({0x15+i:f'ldc {i-1}' for i in range(10)})
br=['br','brfalse','brtrue','beq','bge','bgt','ble','blt','bne','bge.un','bgt.un','ble.un','blt.un']
def dis(rva):
    o=off(rva); h=d[o]
    if h&3==2: c=o+1; l=h>>2
    else: l,=U('I',o+4); c=o+12
    i=0; out=[]
    while i<l:
        a=i; b=d[c+i]; i+=1
        if b in one: s=one[b]
        elif b==0x1f: s=f'ldc {U("b",c+i)[0]}'; i+=1
        elif b==0x20: s=f'ldc {U("i",c+i)[0]:#x}'; i+=4
        elif b in(0x0e,0x0f,0x10,0x11,0x12,0x13): s={0x0e:'ldarg',0x0f:'ldarga',0x10:'starg',0x11:'ldloc',0x12:'ldloca',0x13:'stloc'}[b]+str(d[c+i]); i+=1
        elif 0x2b<=b<=0x37: s=f'{br[b-0x2b]} {i+1+U("b",c+i)[0]:x}'; i+=1
        elif 0x38<=b<=0x44: s=f'{br[b-0x38]} {i+4+U("i",c+i)[0]:x}'; i+=4
        elif b in(0xdd,): s=f'leave {i+4+U("i",c+i)[0]:x}'; i+=4
        elif b==0xde: s=f'leave {i+1+U("b",c+i)[0]:x}'; i+=1
        elif b==0x45: k,=U('I',c+i); s='switch '+str([hex(i+4+4*k+x) for x in U('%di'%k,c+i+4)]); i+=4+4*k
        elif b in(0x22,): s=f'ldc.r4 {U("f",c+i)[0]}'; i+=4
        elif b in(0x21,0x23): s=f'ldc8 {U("d" if b==0x23 else "q",c+i)[0]}'; i+=8
        elif b==0xfe:
            e=d[c+i]; i+=1; s={1:'ceq',2:'cgt',3:'cgt.un',4:'clt',5:'clt.un'}.get(e,f'fe{e:02x}')
            if e in(6,7,0x15,0x16): s+=' '+tok(U('I',c+i)[0]); i+=4
            elif e in(9,10,11,12,13,14): s+=str(U('H',c+i)[0]); i+=2
        elif b in(0x27,0x28,0x29,0x6f,0x70,0x71,0x72,0x73,0x74,0x75,0x79,0x7b,0x7c,0x7d,0x7e,0x7f,0x80,0x81,0x8c,0x8d,0x8f,0xa3,0xa4,0xa5,0xc2,0xc6,0xd0):
            s={0x28:'call',0x6f:'callvirt',0x72:'ldstr',0x73:'newobj',0x7b:'ldfld',0x7d:'stfld',0x7e:'ldsfld',0x80:'stsfld',0x8d:'newarr'}.get(b,f'op{b:02x}')+' '+tok(U('I',c+i)[0]); i+=4
        else: s=f'?{b:02x}'
        out.append((a,s))
    return out
ext={i for i,(r,_) in enumerate(M) if not r}
names={M[i][1] for i in ext}
print('external functions declared:',len(names)); print('StopISP/StopDDC declared:',[n for n in names if n.startswith('Stop')])
bodies=0
for rva,nm in M:
    if not rva: continue
    bodies+=1; ins=dis(rva)
    unk=[s for _,s in ins if s.startswith('?')]
    hit=[s.split(' ',1)[1] for _,s in ins if s.startswith(('call ','callvirt ','fe06','op')) and s.split(' ',1)[-1] in names]
    if hit or unk: print(nm,'calls',hit,'undecoded',unk)
print('method bodies scanned:',bodies)
