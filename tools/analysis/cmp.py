import sys,re,math,collections
a=open(sys.argv[1],'rb').read(); b=open(sys.argv[2],'rb').read()
print("sizes",len(a),len(b),hex(len(a)),"identical" if a==b else "differ")
B=0x10000
def ent(x):
    c=collections.Counter(x);n=len(x);return -sum(v/n*math.log2(v/n) for v in c.values())
print("bank  diffbytes  entA entB  ffA ffB headA")
for o in range(0,max(len(a),len(b)),B):
    x,y=a[o:o+B],b[o:o+B]
    print(f"{o//B:02x}  {sum(p!=q for p,q in zip(x,y)):6d}  {ent(x):.2f} {ent(y):.2f}  {x.count(255):5d} {y.count(255):5d}  {x[:12].hex()}")
for n,d in(("F06",a),("F08",b)):
    print("==",n,"strings of interest, sum16",hex(sum(d)&0xffff))
    for m in re.finditer(rb"[\x20-\x7e]{6,}",d):
        s=m.group()
        if re.search(rb"FW ?:|Panel|20\d{6}|LG |FO48|AORUS|GIGABYTE|APCS|AOCS|ASBL|TPC|GSR|TSS|OLED|ISP|CRC|r9\d\d\d",s,re.I): print(hex(m.start()),s[:100])
