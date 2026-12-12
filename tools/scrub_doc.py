import io
p=r"D:\Dev\PlatformIO\projects\esp32s3-tft\ESP32-S3-硬件配置手册.md"
s=io.open(p,encoding="utf-8").read()
old="`CMCC-45Vn-5G` 是 5G，要用 `CMCC-45Vn`"
new="名字带 `-5G` 的那个是 5G，要用不带 `-5G` 的 2.4G SSID"
assert s.count(old)==1
s=s.replace(old,new)
io.open(p,"w",encoding="utf-8",newline="\r\n").write(s)
print("scrubbed")
