import struct,io
p=r"C:\Users\1692360\Desktop\小智原厂备份\esp32s3-original-16MB.bin"
d=open(p,"rb").read()
off=0x8000
print("magic",hex(struct.unpack_from("<H",d,off)[0]))
for i in range(20):
    e=d[off+i*32:off+(i+1)*32]
    if e[:2]==b"\xaa\x50":
        typ,sub,o,sz=e[2],e[3],struct.unpack_from("<I",e,4)[0],struct.unpack_from("<I",e,8)[0]
        name=e[12:28].split(b"\x00")[0].decode(errors="replace")
        print(name,typ,sub,hex(o),hex(sz))
    else:
        break
