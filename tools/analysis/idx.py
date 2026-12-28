import sys
d=open(sys.argv[1],'rb').read()
b=d[0x10000:0x20000]
# ADD A,#lo ... (E4|EE|ED|74 xx) 34 hi within 8 bytes, or ADD/MOV with 7B/7A/79 pointer tag FF
seen={}
for i in range(0x52ca,0xfff0):
    if b[i]==0x24:
        for j in range(i+2,i+9):
            if b[j]==0x34 and 0xc6<=b[j+1]<=0xce: 
                w=b[j+1]<<8|b[i+1]; seen.setdefault(w,[]).append(i); break
for w in sorted(seen): print('base',hex(w),'used at',[hex(x) for x in seen[w]][:8])
print('--direct loads in bank 1 to C600-CE00')
for i in range(0x52ca,0xfff0):
    if (b[i]==0x90 and 0xc6<=b[i+1]<=0xce): w=b[i+1]<<8|b[i+2]
    elif b[i]==0x7a and 0xc6<=b[i+1]<=0xce and b[i+2]==0x79: w=b[i+1]<<8|b[i+3]
    else: continue
    print(hex(i),hex(w),b[i-4:i+8].hex(' '))
# entropy-ish map: code vs data of bank 1
print('--RET/LCALL density per 0x400 (code marker)')
print(' '.join(f"{o:04x}:{sum(b[o:o+0x400].count(x) for x in (0x12,0x90,0xe0,0x22))}" for o in range(0x5000,0x10000,0x400)))
