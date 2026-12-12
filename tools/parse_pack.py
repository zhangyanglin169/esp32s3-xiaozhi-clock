import struct
def parse(p):
    d=open(p,"rb").read()
    n=struct.unpack_from("<I",d,0)[0]
    off=4; out=[]
    for i in range(n):
        name=d[off:off+32].split(b"\x00")[0].decode()
        off+=32
        nf=struct.unpack_from("<I",d,off)[0]; off+=4
        files={}
        for j in range(nf):
            fn=d[off:off+32].split(b"\x00")[0].decode(); off+=32
            fo,fs=struct.unpack_from("<II",d,off); off+=8
            files[fn]=(fo,fs)
        info=""
        for k in ("_MODEL_INFO_",):
            if k in files:
                fo,fs=files[k]; info=d[fo:fo+fs].split(b"\x00")[0].decode(errors="replace")
        out.append((name,{k:(hex(v[0]),v[1]) for k,v in files.items()},info))
    return out
for p in [r"D:\Dev\PlatformIO\projects\esp32s3-tft\tools\factory_model.bin",
          r"D:\Dev\PlatformIO\core\packages\framework-arduinoespressif32-libs\esp32s3\esp_sr\srmodels.bin"]:
    print("=====",p)
    for e in parse(p): print(e[0], e[2]); print("   ", e[1])
