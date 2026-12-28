import sys
d=open(sys.argv[1],'rb').read()
i=d.find(b"7z\xbc\xaf\x27\x1c")
print("7z offset",i,"of",len(d))
assert i>0
open(sys.argv[2],'wb').write(d[i:])
