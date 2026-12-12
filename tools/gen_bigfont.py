# 生成 26px 1bpp 日期大字库（只含日期/星期用到的字形），输出 src/bigfont.h
from PIL import Image, ImageDraw, ImageFont

SIZE = 26
BASE_Y = 40          # 画布上的基线
TOP = BASE_Y - 20    # 取字形纵向范围：基线 -20 ~ +5（共 26 行）
H = 26
CHARS = "0123456789" + "月日周" + "一二三四五六"

f = ImageFont.truetype(r"C:\Windows\Fonts\msyhbd.ttc", SIZE)

out = []
for ch in CHARS:
    img = Image.new("L", (80, 80), 0)
    d = ImageDraw.Draw(img)
    d.text((20, BASE_Y), ch, font=f, fill=255, anchor="ls")
    px = img.load()
    # 取纵向 26 行、横向裁剪到有墨迹的范围
    xs = [x for x in range(80) for y in range(TOP, TOP + H) if px[x, y] > 110]
    if xs:
        x0, x1 = min(xs), max(xs)
    else:
        x0, x1 = 0, 0
    rows = []
    for y in range(TOP, TOP + H):
        bits = 0
        for x in range(x0, x1 + 1):
            if px[x, y] > 110:
                bits |= 1 << (x1 - x)
        rows.append(bits)
    w = x1 - x0 + 1
    cp = ord(ch)
    out.append((cp, w, rows, ch))

lines = []
lines.append("// 自动生成，勿手改：tools/gen_bigfont.py（微软雅黑粗体 26px，1bpp）")
lines.append("#pragma once")
lines.append("#include <stdint.h>")
lines.append("")
lines.append("#define BIG_H 26")
lines.append("struct BigGlyph { uint32_t cp; uint8_t w; uint32_t rows[BIG_H]; };")
lines.append("")
lines.append("static const BigGlyph BIG_GLYPHS[] = {")
for cp, w, rows, ch in out:
    lines.append("    {0x%04X, %d, {" % (cp, w))
    for i in range(0, H, 6):
        lines.append("        " + ", ".join("0x%07Xu" % r for r in rows[i:i + 6]) + ",")
    lines.append("    }},")
lines.append("};")
lines.append("")
lines.append("static const int BIG_N = sizeof(BIG_GLYPHS) / sizeof(BIG_GLYPHS[0]);")

with open(r"D:\Dev\PlatformIO\projects\esp32s3-tft\src\bigfont.h", "w", encoding="utf-8") as fp:
    fp.write("\n".join(lines) + "\n")

for cp, w, rows, ch in out:
    print(ch, cp, "w=", w, "ink=", sum(bin(r).count("1") for r in rows))