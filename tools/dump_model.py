p=r"C:\Users\1692360\Desktop\小智原厂备份\esp32s3-original-16MB.bin"
d=open(p,"rb").read()
m=d[0x10000:0x10000+0xF0000]
open(r"D:\Dev\PlatformIO\projects\esp32s3-tft\tools\factory_model.bin","wb").write(m)
print("len",len(m))
import re
# printable strings
strs=re.findall(rb"[ -~]{4,}",m)
uniq=[]
for s in strs:
    t=s.decode()
    if any(k in t.lower() for k in ("wn","model","hiesp","xiaozhi","乐鑫","sr")):
        uniq.append(t)
print(len(strs))
for t in uniq[:80]: print(repr(t))
