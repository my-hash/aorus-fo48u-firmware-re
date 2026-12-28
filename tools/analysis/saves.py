import sys; sys.path.insert(0,sys.argv[2])
from emu51 import Cpu
from build_patch import build
src=open(sys.argv[1],'rb').read(); blank=bytearray(src); assert blank[0x12b005:0x12b007]==b'\x44\x01'; blank[0x12b006]=0
for name,img in (('original',src),('due bit blanked',bytes(blank)),('patched',build(src))):
    c=Cpu(img); n=[0]
    c.hooks[(0x12,0xFBC9)]=lambda s:n.__setitem__(0,n[0]+1)
    c.hooks[0x2AC4]=lambda s:None; c.hooks[(0x12,0xFB9F)]=lambda s:None
    c.x[0xD13E]=10; c.x[0xD12F]=10          # hour 10, last clean at hour 10
    for _ in range(24*60): c.call(0x12,0xAF59)
    print(name,'hours now',c.x[0xD13D]<<8|c.x[0xD13E],'saves in 24 h:',n[0])
