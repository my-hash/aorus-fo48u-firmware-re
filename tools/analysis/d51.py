# banked 8051 helper: linear disassembly + stub resolution. import or run: d51.py IMG dis BANK:ADDR LEN | refs HEXWORD | thunks
import sys,re
A=['A','DPTR']
def reg(n): return '@R%d'%(n-6) if n in(6,7) else 'R%d'%(n-8)
def build():
    T={}
    fixed={0x00:('NOP',''),0x02:('LJMP','w'),0x03:('RR A',''),0x04:('INC A',''),0x05:('INC','d'),0x10:('JBC','br'),0x12:('LCALL','w'),0x13:('RRC A',''),0x14:('DEC A',''),0x15:('DEC','d'),0x20:('JB','br'),0x22:('RET',''),0x23:('RL A',''),0x24:('ADD A,','i'),0x25:('ADD A,','d'),0x30:('JNB','br'),0x32:('RETI',''),0x33:('RLC A',''),0x34:('ADDC A,','i'),0x35:('ADDC A,','d'),0x40:('JC','r'),0x42:('ORL','dA'),0x43:('ORL','di'),0x44:('ORL A,','i'),0x45:('ORL A,','d'),0x50:('JNC','r'),0x52:('ANL','dA'),0x53:('ANL','di'),0x54:('ANL A,','i'),0x55:('ANL A,','d'),0x60:('JZ','r'),0x62:('XRL','dA'),0x63:('XRL','di'),0x64:('XRL A,','i'),0x65:('XRL A,','d'),0x70:('JNZ','r'),0x72:('ORL C,','b'),0x73:('JMP @A+DPTR',''),0x74:('MOV A,','i'),0x75:('MOV','di'),0x80:('SJMP','r'),0x82:('ANL C,','b'),0x83:('MOVC A,@A+PC',''),0x84:('DIV AB',''),0x85:('MOV','sd'),0x90:('MOV DPTR,','w'),0x92:('MOV','bC'),0x93:('MOVC A,@A+DPTR',''),0x94:('SUBB A,','i'),0x95:('SUBB A,','d'),0xA0:('ORL C,/','b'),0xA2:('MOV C,','b'),0xA3:('INC DPTR',''),0xA4:('MUL AB',''),0xA5:('DB A5',''),0xB0:('ANL C,/','b'),0xB2:('CPL','b'),0xB3:('CPL C',''),0xB4:('CJNE A,','ir'),0xB5:('CJNE A,','dr'),0xC0:('PUSH','d'),0xC2:('CLR','b'),0xC3:('CLR C',''),0xC4:('SWAP A',''),0xC5:('XCH A,','d'),0xD0:('POP','d'),0xD2:('SETB','b'),0xD3:('SETB C',''),0xD4:('DA A',''),0xD5:('DJNZ','dr'),0xE0:('MOVX A,@DPTR',''),0xE2:('MOVX A,@R0',''),0xE3:('MOVX A,@R1',''),0xE4:('CLR A',''),0xE5:('MOV A,','d'),0xF0:('MOVX @DPTR,A',''),0xF2:('MOVX @R0,A',''),0xF3:('MOVX @R1,A',''),0xF4:('CPL A',''),0xF5:('MOV','dA')}
    T.update(fixed)
    for h in range(8): T[h<<5|1]=('AJMP','a'); T[h<<5|0x11]=('ACALL','a')
    rows={0:('INC %s',''),1:('DEC %s',''),2:('ADD A,%s',''),3:('ADDC A,%s',''),4:('ORL A,%s',''),5:('ANL A,%s',''),6:('XRL A,%s',''),7:('MOV %s,','i'),8:('MOV d,%s','D'),9:('SUBB A,%s',''),10:('MOV %s,','d'),11:('CJNE %s,','ir'),12:('XCH A,%s',''),13:('DJNZ %s','r'),14:('MOV A,%s',''),15:('MOV %s,A','')}
    for r,(t,f) in rows.items():
        for n in range(6,16):
            op=r<<4|n
            if r==13 and n<8: T[op]=('XCHD A,%s'%reg(n),''); continue
            T[op]=(t%reg(n),f)
    return T
T=build(); L={'':1,'w':3,'d':2,'i':2,'r':2,'b':2,'bC':2,'dA':2,'di':3,'sd':3,'br':3,'ir':3,'dr':3,'a':2,'D':2}
def one(m,p):
    n,f=T[m[p]]; l=L[f]; b=m[p+1:p+l]; tgt=None
    if len(b)<l-1: return p+1,'DB',None,'x'
    rel=lambda x:(p+l+(x-256 if x>127 else x))&0xffff
    if f=='w': v=b[0]<<8|b[1]; s=f'{n} {v:04X}'; tgt=v if 'DPTR' not in n else None
    elif f=='a': tgt=((p+2)&0xF800)|(m[p]>>5)<<8|b[0]; s=f'{n} {tgt:04X}'
    elif f=='r': tgt=rel(b[0]); s=f'{n} {tgt:04X}'
    elif f in('br','ir','dr'): tgt=rel(b[1]); s=f"{n} {'#' if f=='ir' else ''}{b[0]:02X},{tgt:04X}"
    elif f=='i': s=f'{n}#{b[0]:02X}'
    elif f=='di': s=f'{n} {b[0]:02X},#{b[1]:02X}'
    elif f=='sd': s=f'{n} {b[1]:02X},{b[0]:02X}'
    elif f=='dA': s=f'{n} {b[0]:02X},A'
    elif f=='bC': s=f'{n} {b[0]:02X},C'
    elif f=='D': s=n.replace('d,',f'{b[0]:02X},')
    elif f: s=f'{n} {b[0]:02X}'
    else: s=n
    return p+l,s,tgt,n.split()[0]
class Img:
    def __init__(s,path):
        s.d=open(path,'rb').read(); s.b=[s.d[i:i+65536] for i in range(0,len(s.d),65536)]
        # bank-switch stubs: common LJMP targets following MOV DPTR,#w ; learn entry->bank below
        s.sw={}
if __name__=='__main__':
    I=Img(sys.argv[1]); c=sys.argv[2]
    if c=='dis':
        for a in sys.argv[3:]:
            k,x,n=a.split(':'); m=I.b[int(k,16)]; p=int(x,16); e=p+int(n,16); print('==',a)
            while p<e:
                q,s,t,_=one(m,p); print(f'{p:04X}  {m[p:q].hex():8} {s}'); p=q
    if c=='common':
        n=0
        while all(I.b[k][n]==I.b[0][n] for k in range(0x14)): n+=1
        print('identical prefix across code banks',hex(n))
        from collections import Counter
        C=Counter()
        for i in range(0,n-6):
            m=I.b[0]
            if m[i]==0x90 and m[i+3]==2: C[m[i+4]<<8|m[i+5]]+=1
        print([(hex(a),v) for a,v in sorted(C.items()) if v>3])
