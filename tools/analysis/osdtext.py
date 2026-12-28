import sys
d=open(sys.argv[1],'rb').read()
def ch(b):
    c=b+38
    return chr(c) if 97<=c<=122 else ('?' if c>=127 else chr(c) if 48<=c<=90 else f'<{b:02x}>')
for r in sys.argv[2:]:
    a,e=(int(x,16) for x in r.split('-'))
    for o in range(a,e,64): print(hex(o),''.join(ch(b) for b in d[o:o+64]))
    print()
