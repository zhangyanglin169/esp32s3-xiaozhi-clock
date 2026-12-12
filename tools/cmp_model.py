import re
for p in [r"D:\Dev\PlatformIO\projects\esp32s3-tft\tools\factory_model.bin", r"D:\Dev\PlatformIO\core\packages\framework-arduinoespressif32-libs\esp32s3\esp_sr\srmodels.bin"]:
    d=open(p,"rb").read()
    print("==",p,len(d))
    for m in re.finditer(rb"wakeNet[ -~]{0,80}", d):
        print(repr(m.group().decode(errors="replace")))
    i=d.find(b"wn9_index")
    print("wn9_index at",hex(i) if i>=0 else -1)
    print(d[:64].hex())
