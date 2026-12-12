# 离线预览：26px 日期大字（按墨迹居中）+ 新七段（留缝、方角）
import re
from PIL import Image, ImageDraw

SRC = r"D:\Dev\PlatformIO\projects\esp32s3-tft\src\bigfont.h"
txt = open(SRC, encoding="utf-8").read()

# 解析字形表
glyphs = {}
for m in re.finditer(r"\{0x([0-9A-F]+), (\d+), \{(.*?)\}\},", txt, re.S):
    cp = int(m.group(1), 16); w = int(m.group(2))
    nums = [int(v, 16) for v in re.findall(r"0x([0-9A-F]+)u", m.group(3))]
    glyphs[cp] = (w, nums)

W, H = 240, 320
img = Image.new("RGB", (W, H), (6, 10, 26))
d = ImageDraw.Draw(img)
YEL = (255, 220, 0)

def tile(x, y, w, h):
    d.rounded_rectangle([x, y, x + w - 1, y + h - 1], 8, fill=(12, 18, 46), outline=(40, 60, 120))

def big_text(s, cx, cy, color=(255, 255, 255)):
    items, total, top, bot = [], 0, 99, -1
    for ch in s:
        if ch == " ":
            items.append(None); total += 7; continue
        g = glyphs.get(ord(ch))
        if not g: return False
        items.append(g); total += g[0] + 2
        for r, bits in enumerate(g[1]):
            if bits:
                top = min(top, r); bot = max(bot, r)
    y0 = cy - (top + bot + 1) // 2
    x = cx - total // 2
    for g in items:
        if g is None:
            x += 7; continue
        w, rows = g
        for r, bits in enumerate(rows):
            col = 0
            while col < w:
                if not (bits >> (w - 1 - col)) & 1:
                    col += 1; continue
                run = 1
                while col + run < w and (bits >> (w - 1 - col - run)) & 1:
                    run += 1
                d.rectangle([x + col, y0 + r, x + col + run - 1, y0 + r], fill=color)
                col += run
        x += w + 2
    return True

SEG = [0x3F,0x06,0x5B,0x4F,0x66,0x6D,0x7D,0x07,0x7F,0x6F]

def seg7(x, y, w, h, t, dv, c):
    s = SEG[dv]; hh = h // 2; g = 2
    hx, hw = x + t + g, w - 2 * (t + g)
    vy1, vh1 = y + t + 1, hh - t - 2
    vy2, vh2 = y + hh + 1, h - t - 1 - (y + hh + 1) + y
    def R(a, b, cw, ch):
        d.rectangle([a, b, a + cw - 1, b + ch - 1], fill=c)
    if s & 0x01: R(hx, y, hw, t)
    if s & 0x40: R(hx, y + hh - t // 2, hw, t)
    if s & 0x08: R(hx, y + h - t, hw, t)
    if s & 0x20: R(x, vy1, t, vh1)
    if s & 0x10: R(x, vy2, t, vh2)
    if s & 0x02: R(x + w - t, vy1, t, vh1)
    if s & 0x04: R(x + w - t, vy2, t, vh2)

tile(6, 46, 228, 92)
dw, dh, th, gap, cgap = 30, 64, 7, 5, 6
totalW = dw * 4 + cgap * 2 + gap
x0 = 10 + (170 - totalW) // 2
y0 = 62
for i, dv in enumerate([1, 2, 3, 4]):
    seg7(x0 + i * (dw + gap + cgap), y0, dw, dh, th, dv, (255, 255, 255))

tile(6, 254, 228, 30)
ok = big_text("12月11日 周五", 120, 269)
print("big ok", ok)
print("总宽检查：", sum(glyphs[ord(c)][0] + 2 for c in "12月11日 周五" if c != " ") )

tile(6, 290, 228, 24)
img.resize((W * 2, H * 2), Image.NEAREST).save(r"D:\Dev\PlatformIO\projects\esp32s3-tft\tools\preview_seg.png")
print("saved")