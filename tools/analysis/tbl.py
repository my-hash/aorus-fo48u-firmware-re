import sys
d=open(sys.argv[1],'rb').read()
# anchor: "Image Sticking Prevention" at 1CA45 ... walk strings (FF-terminated) from there
o=0x1CA21
while d[o-1]!=0xff:o-=1
strs=[];p=o
while p<0x1CC70:
    e=d.index(b'\xff',p); strs.append((p,e-p)); p=e+1
ne=[(a,l) for a,l in strs if l]
print([(hex(a),l) for a,l in ne][:24])
st=[a for a,l in ne]
# keep spacing-based search: any 3 consecutive starts as words, any stride 2..12, BE/LE, any base
import struct
for be in(1,0):
    W=[(d[i]<<8|d[i+1]) if be else (d[i+1]<<8|d[i]) for i in range(len(d)-1)]
    for k in range(min(14,len(st)-2)):
        a,b=st[k+1]-st[k],st[k+2]-st[k+1]
        if a==b: continue
        for s in range(2,13):
            for i in range(0,len(W)-2*s):
                if W[i+s]-W[i]==a and W[i+2*s]-W[i+s]==b:
                    print('BE' if be else 'LE','msg',k,'stride',s,'at',hex(i),'base word',hex(W[i]),'base-delta',hex((W[i]-st[k])&0xffff),d[i-4:i+20].hex(' '))
