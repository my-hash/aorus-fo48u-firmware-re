import sys; sys.path.insert(0,sys.argv[1])
from emu51 import Cpu
img=open(sys.argv[2],'rb').read()
import random
for seed in (1,2):
    random.seed(seed); c=Cpu(img)
    init={a:random.randrange(256) for a in range(0xD100,0xD700)}
    init.update({0xD13D:0x14,0xD13E:0xAB,0xD13F:7,0xD12D:2,0xD12E:0x14,0xD12F:0xA8,0xD130:0,0xD131:142,0xD132:0,0xD133:3,0xCFDF:0})
    for a,v in init.items(): c.x[a]=v
    log=[]
    names={(0,0x005E):'save-to-flash',(12+6,0xD24B):'hide menu',(6,0xE30F):'E30F settings reset',(5,0xF9DC):'second copy zeroed',(7,0x7C1E):'7C1E',(0x12,0xBB43):'BB43',(0x12,0xFB9F):'save hours',(0x12,0xFBC9):'save clean flags',(7,0xFE9F):'save D639 block'}
    for k,n in names.items():
        c.hooks[k]=(lambda s,n=n: log.append((n,'R7=%02X'%s.R(7))))
    try: c.call(7,0xC42B)
    except Exception as e: print('stopped:',type(e).__name__,e)
    print('seed',seed,'calls:',log)
    print('  changed:',{hex(a):(hex(v),hex(c.x[a])) for a,v in init.items() if c.x[a]!=v})
