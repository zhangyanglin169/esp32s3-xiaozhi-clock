import re
p=r"D:\Dev\PlatformIO\core\packages\framework-arduinoespressif32-libs\esp32s3\lib\libwakenet.a"
d=open(p,"rb").read()
for pat in [rb"wakenet9[a-z]?", rb"tts1h\d", rb"v1h\d+", rb"wakeNet9[ -~]{0,40}", rb"hiesp", rb"nihaoxiaozhi"]:
    s=set(m.group().decode(errors="replace") for m in re.finditer(pat,d))
    print(pat, sorted(s)[:20])
