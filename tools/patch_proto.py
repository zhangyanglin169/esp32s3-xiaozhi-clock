import io
P = r"D:\Dev\PlatformIO\projects\esp32s3-tft\src\main.cpp"
raw = io.open(P, encoding="utf-8", newline="").read()
crlf = "\r\n" in raw
s = raw.replace("\r\n", "\n")
old = "// 采集：先把 I2S 读到的碎片样本攒够 960 个"
assert s.count(old) == 1
s = s.replace(old, "static void xzSendTxt(const char *js);   // 定义在后面，这里先声明\n\n" + old)
out = s.replace("\n", "\r\n") if crlf else s
io.open(P, "w", encoding="utf-8", newline="").write(out)
print("ok")
