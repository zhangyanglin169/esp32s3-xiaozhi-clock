# 最终版预览：新七段（t8/vg1 直角）+ 26px 日期按墨迹居中
import re
from PIL import Image, ImageDraw
from PIL import ImageFont

SRC = r"D:\Dev\PlatformIO\projects\esp32s3-tft\src\bigfont.h"
txt = open(SRC, encoding="utf-8").read()
glyphs = {}
for m in re.finditer(r"\{0x([0-9A-F]+), (\d+), \{(.*?)\}\},", txt, re.S):
    glyphs[int(m.group(1), 16)] = (int(m.group(2)), [int(v, 16) for v in re.findall(r"0x([0-9A-F]+)u", m.group(3))])

W, H = 240, 320
img = Image.new("RGB", (W, H), (6, 10, 26))
d = ImageDraw.Draw(img)
f16 = ImageFont.truetype(r"C:\Windows\Fonts\msyhbd.ttc", 15)

def tile(x, y, w, h):
    d.rounded_rectangle([x, y, x + w - 1, y + h - 1], 8, fill=(12, 18, 46), outline=(40, 60, 120))

def big_text(s, cx, cy, color=(255, 255, 255)):
    items, total, top, bot = [], 0, 99, -1
    for ch in s:
        if ch == " ":
            items.append(None); total += 7; continue
        g = glyphs[ord(ch)]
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

SEG = [0x3F,0x06,0x5B,0x4F,0x66,0x6D,0x7D,0x07,0x7F,0x6F]

def seg7(x, y, w, h, t, dv, c=(255, 255, 255)):
    s = SEG[dv]; hh = h // 2; vg = 1
    hx, hw = x + t, w - 2 * t
    vy1, vh1 = y + t + vg, hh - t - vg
    vy2, vh2 = y + hh + 1, h - t - vg - (hh + 1)
    def R(a, b, cw, ch): d.rectangle([a, b, a + cw - 1, b + ch - 1], fill=c)
    if s & 0x01: R(hx, y, hw, t)
    if s & 0x40: R(hx, y + hh - t // 2, hw, t)
    if s & 0x08: R(hx, y + h - t, hw, t)
    if s & 0x20: R(x, vy1, t, vh1)
    if s & 0x10: R(x, vy2, t, vh2)
    if s & 0x02: R(x + w - t, vy1, t, vh1)
    if s & 0x04: R(x + w - t, vy2, t, vh2)

# 顶栏
tile(6, 6, 228, 34)
d.text((14, 14), "郴州 十一月 初三 大雪", font=f16, fill=(255, 255, 255))
d.ellipse([218, 19, 226, 27], fill=(0, 220, 90))

# 时间
tile(6, 46, 228, 92)
dw, dh, th, gap, cw, cgap = 32, 66, 8, 4, 8, 5
totalW = dw * 4 + gap * 2 + cgap * 2 + cw
x0 = 10 + (170 - totalW) // 2
ty = 46 + (92 - dh) // 2
xs = x0
for dv in [2, 3]:
    seg7(xs, ty, dw, dh, th, dv); xs += dw + gap
xs += cgap
cx = xs + cw // 2
d.ellipse([cx - 4, ty + dh // 2 - 15, cx + 4, ty + dh // 2 - 7], fill=(255, 255, 255))
d.ellipse([cx - 4, ty + dh // 2 + 7, cx + 4, ty + dh // 2 + 15], fill=(255, 255, 255))
xs += cw + cgap
for dv in [4, 8]:
    seg7(xs, ty, dw, dh, th, dv); xs += dw + gap
f18 = ImageFont.truetype(r"C:\Windows\Fonts\arialbd.ttf", 28)
d.text((230, 76), "56", font=f18, fill=(255, 165, 0), anchor="ra")

# 日期
tile(6, 254, 228, 30)
big_text("12月11日 周五", 120, 269)

tile(6, 290, 228, 24)
d.text((120, 302), "短按BOOT对话 长按BOOT设置", font=f16, fill=(123, 123, 125), anchor="ma")

img.resize((W * 2, H * 2), Image.NEAREST).save(r"D:\Dev\PlatformIO\projects\esp32s3-tft\tools\preview_final.png")
print("总宽", totalW, "x0", x0)