import sys; sys.path.insert(0,sys.argv[1])
from emu51 import Cpu
def run(img,fail=False,regs=None):
    c=Cpu(open(img,'rb').read()); reg=dict(regs or {1:0xd5,0x0b:0x3f}); log=[]
    def ptr(s,b): return s.x[b+1]<<8|s.x[b+2], s.x[b]
    def wr(s):
        a,t=ptr(s,0xc7cb); log.append(('W',[s.R(i) for i in range(8)],'len',s.x[0xc7ca],'extra',s.x[0xc7ce],'ptr %02X:%04X'%(t,a),bytes(s.x[a:a+4]).hex())); s.C=1
    def rd(s):
        a,t=ptr(s,0xc854); log.append(('R',[s.R(i) for i in range(8)],'len',s.x[0xc853],'x57',s.x[0xc857],'ptr %02X:%04X'%(t,a))); s.C=1
    c.hooks[(0,0x0835)]=wr; c.hooks[0x1468]=rd; c.hooks[(0,0xfa82)]=rd
    c.W(7,0x64); n=c.call(0x13,0x7f86); return c,log,n
for img in sys.argv[2:]:
    c,log,n=run(img); print(img.split('/')[-1],'steps',n,'stack used',c.maxsp-0x80)
    for l in log: print('  ',l)
    print('   xdata written',sorted({'%04X'%w[2] for w in c.xw}),'idata59',c.i[0x59])
