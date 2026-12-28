# find OSD words stored in an unknown font encoding, by letter-to-letter differences
import sys,re
d=open(sys.argv[1],'rb').read()
def find(w):
    k=[(ord(c)-ord(w[0]))&255 for c in w]; out=[]
    b0=range(256)
    for b in b0:
        p=bytes((b+x)&255 for x in k); i=d.find(p)
        while i>=0: out.append((i,b)); i=d.find(p,i+1)
    return out
from collections import Counter
for w in ['rightness','ontrast','harpness','tabilize','ixel','lean','creen','efresh','mage','etention','rotect','imming','tandby','BRIGHTNESS','STABILIZE','PIXEL','CLEAN','REFRESH','PROTECT','minutes','hours','lease','ower']:
    r=find(w); c=Counter((b-ord(w[0]))&255 for _,b in r)
    print(f'{w:11}',len(r),'shift',c.most_common(3),[hex(i) for i,_ in r[:6]])
