import sys
sys.path.insert(0,sys.argv[2])
import d51
I=d51.Img(sys.argv[1]); d=I.d
p=0x1D95A
while d[p-3]==0xff and d[p-2]>=0x50: p-=3
e=0x1D95A
while d[e]==0xff and d[e+1]>=0x50: e+=3
print('table',hex(p),'-',hex(e),'entries',(e-p)//3)
def txt(a):
    s=''
    for x in d[0x10000+a:0x10000+a+70]:
        if x==0xff:break
        s+=' ' if x==1 else chr(x+38) if 0x3b<=x<=0x54 else chr(x+35) if 0x1e<=x<=0x26 else chr(x+34) if 0x27<=x<=0x37 else '|' if x==0xfd else '.'
    return s
N=(e-p)//3
for k in range(N):
    a=d[p+3*k+1]<<8|d[p+3*k+2]; print(f'{k:02X} {a:04X} {txt(a)}')
for base in (p,):
    for off in (0,1,2):
        w=(base+off)&0xffff
        for i in range(0x52ca,0x140000-4):
            if (d[i]==0x90 and d[i+1]==w>>8 and d[i+2]==w&255) or (d[i]==0x24 and d[i+1]==w&255 and (w>>8) in d[i+2:i+9]):
                print('ref+%d'%off,hex(i),d[i-14:i+22].hex(' '))
