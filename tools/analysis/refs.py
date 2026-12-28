import sys; sys.path.insert(0,sys.path[0] if sys.path else '.')
import importlib.util
sp=importlib.util.spec_from_file_location('d51',sys.argv[2]); m=importlib.util.module_from_spec(sp); sp.loader.exec_module(m)
I=m.Img(sys.argv[1]); d=I.d
# where do messages start: first glyph byte after a run of ff (1b0..)
starts=[]; 
for i in range(0x1ca00,0x1cc70):
    if d[i-1]==0xff and d[i]!=0xff: starts.append(i)
print('segments',[hex(x) for x in starts])
for s in starts:
    for v in range(s-4,s+1):
        a=v&0xffff; hi,lo=a>>8,a&255
        for i in range(0x52ca,0x140000-4):
            if i&0xffff<0x52ca: continue
            if (d[i]==0x90 and d[i+1]==hi and d[i+2]==lo) or (d[i]==0x7a and d[i+1]==hi and d[i+2]==0x79 and d[i+3]==lo) or (d[i]==hi and d[i+1]==lo and i>>16==1 and 0xb0<=d[i+2]<=0xd8 and 0xb0<=d[i-2]<=0xd8):
                print(hex(s),'ref',hex(a),'at bank %X:%04X'%(i>>16,i&0xffff),d[i-8:i+12].hex(' '))
