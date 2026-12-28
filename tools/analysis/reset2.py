import sys; sys.path.insert(0,sys.argv[1])
from emu51 import Cpu
import random
img=open(sys.argv[2],'rb').read()
# run BB43 for real; log far targets by hooking only the flash-save primitives
c=Cpu(img); random.seed(3)
init={a:random.randrange(256) for a in range(0xD100,0xD700)}
init[0xD127]=1
for a,v in init.items(): c.x[a]=v
saves=[]
c.hooks[(0,0x005E)]=lambda s: saves.append('buf %02X%02X len %02X%02X -> %02X%02X'%(s.R(2),s.R(1),s.R(4),s.R(5),s.R(6),s.R(7)))
try: c.call(0x12,0xBB43,limit=300000); print('returned')
except Exception as e: print('stopped at %X:%04X'%(c.bank,c.pc),type(e).__name__,e)
print('steps',c.steps,'saves',saves)
ch={a for a,v in init.items() if c.x[a]!=v}
print(len(ch),'settings bytes changed:',' '.join('%04X'%a for a in sorted(ch)))
