import struct
def dump(p, n=320):
    d=open(p,"rb").read()
    print("=====",p,len(d))
    print(d[:n].hex())
    print("".join(chr(b) if 32<=b<127 else "." for b in d[:n]))
    i=d.find(b"_MODEL_INFO_")
    print("MODEL_INFO at", i)
    if i>=0:
        seg=d[max(0,i-8):i+240]
        print(seg.hex())
        print("".join(chr(b) if 32<=b<127 else "." for b in seg))
dump(r"D:\Dev\PlatformIO\projects\esp32s3-tft\tools\factory_model.bin")
dump(r"D:\Dev\PlatformIO\core\packages\framework-arduinoespressif32-libs\esp32s3\esp_sr\srmodels.bin", 400)
