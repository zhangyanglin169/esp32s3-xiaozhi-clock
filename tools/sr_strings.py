import re
p=r"D:\Dev\PlatformIO\core\packages\framework-arduinoespressif32-libs\esp32s3\lib\libespressif__esp-sr.a"
d=open(p,"rb").read()
for pat in [rb"wakenet9[a-z]?", rb"tts1h\d", rb"v1h\d+", rb"wn9[a-z_]*", rb"NIHAOXIAOZHI", rb"esp-sr[ -~]{0,30}"]:
    s=set(m.group().decode(errors="replace") for m in re.finditer(pat,d))
    print(pat, sorted(s)[:30])
