"""Minimal 8051 core with the F06 bank-switching trampoline. Hooks let a test stand in for hardware."""
class Cpu:
    B=0x0b70; SPAN=0x13; COMMON=0x52cb
    def __init__(s,img):
        s.img=img; s.x=bytearray(65536); s.i=bytearray(256); s.f=bytearray(256)
        s.f[0x81]=0x80; s.hooks={}; s.bank=0; s.steps=0; s.maxsp=0; s.xw=[]; s.pc=0
    # special function registers of interest
    A=property(lambda s:s.f[0xe0],lambda s,v:s.f.__setitem__(0xe0,v&255))
    SP=property(lambda s:s.f[0x81],lambda s,v:s.f.__setitem__(0x81,v&255))
    DPTR=property(lambda s:s.f[0x83]<<8|s.f[0x82],lambda s,v:(s.f.__setitem__(0x83,v>>8&255),s.f.__setitem__(0x82,v&255)))
    C=property(lambda s:s.f[0xd0]>>7,lambda s,v:s.f.__setitem__(0xd0,s.f[0xd0]&0x7f|(0x80 if v else 0)))
    def rb(s): return s.f[0xd0]&0x18
    def R(s,n): return s.i[s.rb()+n]
    def W(s,n,v): s.i[s.rb()+n]=v&255
    def code(s,a):
        a&=0xffff; return s.img[(s.bank<<16)+a] if a>=s.COMMON else s.img[a]
    def dr(s,a): 
        if a==0xd0: return s.f[0xd0]&0xfe|bin(s.f[0xe0]).count('1')&1
        return s.i[a] if a<128 else s.f[a]
    def dw(s,a,v):
        if a<128: s.i[a]=v&255
        else: s.f[a]=v&255
    def bit(s,b):
        a=0x20+(b>>3) if b<128 else b&0xf8; return s.dr(a)>>(b&7)&1
    def sbit(s,b,v):
        a=0x20+(b>>3) if b<128 else b&0xf8; m=1<<(b&7); s.dw(a,s.dr(a)&~m|(m if v else 0))
    def push(s,v): s.SP=s.SP+1; s.i[s.SP]=v&255; s.maxsp=max(s.maxsp,s.SP)
    def pop(s): v=s.i[s.SP]; s.SP=s.SP-1; return v
    def add(s,v,c):
        a=s.A; r=a+v+c; s.f[0xd0]=s.f[0xd0]&0x3b|(0x80 if r>255 else 0)|(0x40 if (a&15)+(v&15)+c>15 else 0)|(4 if ((a^r)&(v^r)&0x80) else 0); s.A=r
    def sub(s,v,c):
        a=s.A; r=a-v-c; s.f[0xd0]=s.f[0xd0]&0x3b|(0x80 if r<0 else 0)|(0x40 if (a&15)-(v&15)-c<0 else 0)|(4 if ((a^v)&(a^r)&0x80) else 0); s.A=r
    def call(s,bank,addr,limit=2_000_000):
        s.bank=bank; s.pc=addr; stop=s.SP; s.push(0xfe); s.push(0xfe); n=0
        while not(s.pc==0xfefe and s.SP==stop):
            s.step(); n+=1
            if n>limit: raise RuntimeError('did not return, pc=%X:%04X'%(s.bank,s.pc))
        return n
    def step(s):
        pc=s.pc
        # far call stub: MOV DPTR,#target ; LJMP trampoline(bank). Modelled, not executed bit by bit.
        if pc<s.COMMON and s.code(pc)==0x90 and s.code(pc+3)==2:
            t=s.code(pc+4)<<8|s.code(pc+5)
            if (t-s.B)%s.SPAN==0 and 0<=(t-s.B)//s.SPAN<20:
                tgt=(s.code(pc+1)<<8|s.code(pc+2)); nb=(t-s.B)//s.SPAN
                h=s.hooks.get((nb,tgt)) or s.hooks.get(pc)
                if h: h(s); s.ret(); return
                old=s.bank; hi=s.pop(); lo=s.pop(); s.farstack=getattr(s,'farstack',[]); 
                s.push(lo); s.push(hi); s.push(old); s.push(0xff); s.push(0x0b); s.push(0xff)  # bank save + return via trampoline
                s.farstack.append(old); s.bank=nb; s.pc=tgt; s.i[s.SP-1]=0xfd; s.i[s.SP]=0xfd; return
        if pc==0xfdfd:   # far return
            s.pop(); s.pop(); s.bank=s.farstack.pop(); s.ret(); return
        h=s.hooks.get((s.bank if pc>=s.COMMON else 0,pc))
        if h: h(s); s.ret(); return
        s.steps+=1; op=s.code(pc); b1=s.code(pc+1); b2=s.code(pc+2); lo=op&15; hi=op>>4
        rel=lambda b,n:(pc+n+(b-256 if b>127 else b))&0xffff
        def src():  # operand for low nibble 4..F, returns (value,len)
            if lo==4: return b1,2
            if lo==5: return s.dr(b1),2
            if lo<8: return s.i[s.R(lo-6)],1
            return s.R(lo-8),1
        def setop(v):
            if lo==5: s.dw(b1,v)
            elif lo<8: s.i[s.R(lo-6)]=v&255
            else: s.W(lo-8,v)
        n=1; np=None
        if op&0x1f==1: np=((pc+2)&0xf800)|(op>>5)<<8|b1
        elif op&0x1f==0x11: r=pc+2; s.push(r&255); s.push(r>>8); np=((pc+2)&0xf800)|(op>>5)<<8|b1
        elif op==0: pass
        elif op==2: np=b1<<8|b2
        elif op==0x12: r=pc+3; s.push(r&255); s.push(r>>8); np=b1<<8|b2
        elif op in(0x22,0x32): s.ret(); return
        elif op==3: s.A=s.A>>1|(s.A&1)<<7
        elif op==0x13: c=s.A&1; s.A=s.A>>1|s.C<<7; s.C=c
        elif op==0x23: s.A=(s.A<<1|s.A>>7)&255
        elif op==0x33: c=s.A>>7; s.A=(s.A<<1|s.C)&255; s.C=c
        elif op==4: s.A=s.A+1
        elif op==0x14: s.A=s.A-1
        elif hi==0 and lo>=5: v,n=src(); setop(v+1)
        elif hi==1 and lo>=5: v,n=src(); setop(v-1)
        elif op in(0x10,0x20,0x30):
            v=s.bit(b1); n=3
            if (v and op!=0x30) or (not v and op==0x30): np=rel(b2,3)
            if op==0x10 and v: s.sbit(b1,0)
        elif op in(0x40,0x50): n=2; np=rel(b1,2) if s.C==(op==0x40) else None
        elif op in(0x60,0x70): n=2; np=rel(b1,2) if (s.A==0)==(op==0x60) else None
        elif op==0x80: np=rel(b1,2)
        elif op in(0x42,0x52,0x62): n=2; v=s.dr(b1); s.dw(b1,{4:v|s.A,5:v&s.A,6:v^s.A}[hi])
        elif op in(0x43,0x53,0x63): n=3; v=s.dr(b1); s.dw(b1,{4:v|b2,5:v&b2,6:v^b2}[hi])
        elif hi==2 and lo>=4: v,n=src(); s.add(v,0)
        elif hi==3 and lo>=4: v,n=src(); s.add(v,s.C)
        elif hi==4 and lo>=4: v,n=src(); s.A=s.A|v
        elif hi==5 and lo>=4: v,n=src(); s.A=s.A&v
        elif hi==6 and lo>=4: v,n=src(); s.A=s.A^v
        elif op==0x73: np=(s.A+s.DPTR)&0xffff
        elif op==0x74: s.A=b1; n=2
        elif op==0x75: s.dw(b1,b2); n=3
        elif hi==7 and lo>=6: setop(b1); n=2
        elif op==0x72: s.C=s.C|s.bit(b1); n=2
        elif op==0xa0: s.C=s.C|(1-s.bit(b1)); n=2
        elif op==0x82: s.C=s.C&s.bit(b1); n=2
        elif op==0xb0: s.C=s.C&(1-s.bit(b1)); n=2
        elif op==0x83: s.A=s.code(s.A+pc+1)
        elif op==0x93: s.A=s.code(s.A+s.DPTR)
        elif op==0x84:
            b=s.f[0xf0]; a=s.A; s.C=0
            if b: s.A=a//b; s.f[0xf0]=a%b
        elif op==0xa4: r=s.A*s.f[0xf0]; s.A=r&255; s.f[0xf0]=r>>8; s.C=0
        elif op==0x85: s.dw(b2,s.dr(b1)); n=3
        elif hi==8 and lo>=6: v,_=src(); s.dw(b1,v); n=2
        elif op==0x90: s.DPTR=b1<<8|b2; n=3
        elif op==0x92: s.sbit(b1,s.C); n=2
        elif op==0xa2: s.C=s.bit(b1); n=2
        elif hi==9 and lo>=4: v,n=src(); s.sub(v,s.C)
        elif op==0xa3: s.DPTR=(s.DPTR+1)&0xffff
        elif hi==10 and lo>=6: setop(s.dr(b1)); n=2
        elif op==0xb2: s.sbit(b1,1-s.bit(b1)); n=2
        elif op==0xb3: s.C=1-s.C
        elif hi==11 and lo>=4:
            a,v=(s.A,b1) if lo==4 else (s.A,s.dr(b1)) if lo==5 else (src()[0],b1)
            n=3; s.C=a<v; np=rel(b2,3) if a!=v else None
        elif op==0xc0: s.push(s.dr(b1)); n=2
        elif op==0xd0: s.dw(b1,s.pop()); n=2
        elif op==0xc2: s.sbit(b1,0); n=2
        elif op==0xd2: s.sbit(b1,1); n=2
        elif op==0xc3: s.C=0
        elif op==0xd3: s.C=1
        elif op==0xc4: s.A=(s.A<<4|s.A>>4)&255
        elif hi==12 and lo>=5: v,n=src(); setop(s.A); s.A=v
        elif op==0xd5: v=s.dr(b1)-1&255; s.dw(b1,v); n=3; np=rel(b2,3) if v else None
        elif hi==13 and lo>=8: v=s.R(lo-8)-1&255; s.W(lo-8,v); n=2; np=rel(b1,2) if v else None
        elif op==0xe0: s.A=s.x[s.DPTR]
        elif op==0xf0: s.x[s.DPTR]=s.A; s.xw.append((s.bank,pc,s.DPTR,s.A))
        elif op in(0xe2,0xe3): s.A=s.x[s.f[0xa0]<<8|s.R(op&1)]
        elif op in(0xf2,0xf3): s.x[s.f[0xa0]<<8|s.R(op&1)]=s.A
        elif op==0xe4: s.A=0
        elif hi==14 and lo>=5: v,n=src(); s.A=v
        elif op==0xf4: s.A=s.A^255
        elif hi==15 and lo>=5: _,n=src(); setop(s.A)
        else: raise RuntimeError('opcode %02X at %X:%04X'%(op,s.bank,pc))
        s.pc=pc+n if np is None else np
    def ret(s): h=s.pop(); l=s.pop(); s.pc=h<<8|l
