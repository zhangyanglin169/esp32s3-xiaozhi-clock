import io
root=r"D:\Dev\PlatformIO\projects\esp32s3-tft"

# ---- platformio.ini ----
p=root+r"\platformio.ini"
s=io.open(p,encoding="utf-8",newline="").read()
if "board_build.partitions" not in s:
    old="-DFSPI"  # 占位，不会命中，下面用精确锚点
old="board_build.f_cpu = 240000000L"
assert s.count(old)==1, s.count(old)
s=s.replace(old, old+"\nboard_build.partitions = partitions_wakenet.csv")
io.open(p,"w",encoding="utf-8",newline="").write(s)
print("ini ok")
