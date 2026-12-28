import sys; sys.path.insert(0,sys.argv[1])
from emu51 import Cpu
import random
img=open(sys.argv[2],'rb').read()
allch=None
for seed in (3,4,5):
    c=Cpu(img); random.seed(seed)
    init={a:random.randrange(256) for a in range(0xD100,0xD700)}; init[0xD127]=1
    for a,v in init.items(): c.x[a]=v
    saves=[]; far=[]
    c.hooks[(0,0x005E)]=lambda s: saves.append('%02X%02X+%02X'%(s.R(2),s.R(1),s.R(5)))
    # every call that leaves bank 12 and the common area is display/panel/menu work: skip and list it
    keep={(7,0xFE9F)}
    for b in range(0x14):
        if b==0x12: continue
        for stub in range(0x0C00,0x3400):
            if img[stub]==0x90 and img[stub+3]==0x02:
                t=img[stub+1]<<8|img[stub+2]; n=((img[stub+4]<<8|img[stub+5])-0x0b70)
                if n>=0 and n%0x13==0 and n//0x13==b and (b,t) not in keep:
                    c.hooks[(b,t)]=(lambda s,b=b,t=t: far.append('%X:%04X'%(b,t)))
    try: c.call(0x12,0xBB43,limit=1500000); st='returned'
    except Exception as e: st='stopped %s'%e
    ch={a for a,v in init.items() if c.x[a]!=v}
    allch=ch if allch is None else allch|ch
    print(seed,st,'saves:',sorted(set(saves)))
print(len(allch),'settings bytes rewritten:',' '.join('%04X'%a for a in sorted(allch)))
print('input byte D125 touched:',0xD125 in allch)
