import sys,struct,zlib,re
d=open(sys.argv[1],'rb').read()
for m in re.finditer(re.escape(b"7z\xbc\xaf\x27\x1c"),d):
    i=m.start(); h=d[i:i+32]
    crc,=struct.unpack('<I',h[8:12]); off,size,ncrc=struct.unpack('<QQI',h[12:32])
    ok=zlib.crc32(h[12:32])==crc; end=i+32+off+size
    print(i,"ver",h[6:8].hex(),"startcrc ok",ok,"nextoff",off,"size",size,"end",end,"of",len(d))
    if ok and end<=len(d):
        n=d[i+32+off:end]; print(" header crc ok",zlib.crc32(n)==ncrc, n[:80].hex())
        for name,mid in (("LZMA","030101"),("BCJ2","0303011b"),("BCJ","03030103"),("AES","06f10701")):
            print("  ",name, bytes.fromhex(mid) in n)
print(d[101180-600:101180])
