# run the clean wait 6:CE49 in the emulator with a panel that never reports done; count the 100 ms delays
import sys; sys.path.insert(0,sys.argv[1])
from emu51 import Cpu
img=open(sys.argv[2],'rb').read()
for flag,name in ((0,'short clean'),(1,'long clean')):
  for done in (None,50):
    c=Cpu(img); t=[0]; other=[]
    def delay(s):
        t[0]+=s.R(6)<<8|s.R(7)
        if done and t[0]>=done*100: s.x[0xFE29]=1
    c.hooks[(4,0xFEFB)]=delay
    for k in ((13,0x75AB),(4,0xFEF2),(6,0xE19C),(0x13,0x75AB)):
        c.hooks[k]=(lambda k:lambda s:(other.append(k),s.W(7,0)))(k)
    c.sbit(0x00,flag); c.call(6,0xCE49,limit=20_000_000)
    print(name,'panel done after',done and done*0.1,'s -> returned after',t[0]/1000,'s; carry',c.C,'; other routines called:',sorted({'%X:%04X'%k for k in other}))
