import sys
d=open(sys.argv[1],'rb').read()
B=0x0b70
code=lambda i: i<0x10000 or (i<0x140000 and (i&0xffff)>=0x52ca)
stubs={}
for p in range(0,0x52c0):
    if d[p]==0x90 and d[p+3]==2:
        t=d[p+4]<<8|d[p+5]
        if (t-B)%0x13==0 and 0<=(t-B)//0x13<20: stubs.setdefault(((t-B)//0x13,d[p+1]<<8|d[p+2]),[]).append(p)
for a in sys.argv[2:]:
    b,x=(int(v,16) for v in a.split(':')); hi,lo=x>>8,x&255
    print(f'== {a}  stubs',[hex(p) for p in stubs.get((b,x),[])])
    for op in(0x12,0x02):
        i=(b<<16)+0x52c9
        while (i:=d.find(bytes([op,hi,lo]),i+1))>=0 and i<(b+1)<<16: print(f'  local {"CALL" if op==0x12 else "JMP"} {i>>16:X}:{i&0xffff:04X}',d[i-22:i+6].hex(' '))
    for p in stubs.get((b,x),[]):
        n=0;i=-1
        while (i:=d.find(bytes([0x12,p>>8,p&255]),i+1))>=0:
            if code(i):
                n+=1
                if n<=70: print(f'  far {i>>16:X}:{i&0xffff:04X}',d[i-22:i+6].hex(' '))
        print('  far total',n)
