# 对比几组七段参数：留缝 1px / 字粗 8 / 数字更宽
from PIL import Image, ImageDraw

SEG = [0x3F,0x06,0x5B,0x4F,0x66,0x6D,0x7D,0x07,0x7F,0x6F]
W, H = 240, 560
img = Image.new("RGB", (W, H), (6, 10, 26))
d = ImageDraw.Draw(img)

def tile(x, y, w, h):
    d.rounded_rectangle([x, y, x + w - 1, y + h - 1], 8, fill=(12, 18, 46), outline=(40, 60, 120))

def seg7(x, y, w, h, t, g, dv, c=(255, 255, 255)):
    s = SEG[dv]; hh = h // 2
    hx, hw = x + t + g, w - 2 * (t + g)
    vy1, vh1 = y + t + g, hh - t - g          # 上竖段
    vy2, vh2 = y + hh + 1, h - t - g - (y + hh + 1) + y
    def R(a, b, cw, ch): d.rectangle([a, b, a + cw - 1, b + ch - 1], fill=c)
    if s & 0x01: R(hx, y, hw, t)
    if s & 0x40: R(hx, y + hh - t // 2, hw, t)
    if s & 0x08: R(hx, y + h - t, hw, t)
    if s & 0x20: R(x, vy1, t, vh1)
    if s & 0x10: R(x, vy2, t, vh2)
    if s & 0x02: R(x + w - t, vy1, t, vh1)
    if s & 0x04: R(x + w - t, vy2, t, vh2)

cases = [
    # (标签, dw, dh, t, g(留缝), 数字间距, 冒号间距, 时间 1234 或 1888)
    ("A t8 g1 dw32", 32, 66, 8, 1, 4, 5, [1, 2, 3, 4]),
    ("B t8 g1 dw32 8s", 32, 66, 8, 1, 4, 5, [1, 8, 8, 8]),
    ("C t7 g1 dw30", 30, 64, 7, 1, 5, 6, [1, 2, 3, 4]),
    ("D t9 g1 dw34", 34, 68, 9, 1, 3, 4, [1, 2, 3, 4]),
]
y = 8
for label, dw, dh, t, g, dg, cg, digs in cases:
    tile(6, y, 228, 100)
    totalW = 4 * dw + 2 * (dg + cg)
    x0 = 6 + (228 - totalW) // 2
    yy = y + (100 - dh) // 2
    for i, dv in enumerate(digs):
        seg7(x0 + i * (dw + dg + cg), yy, dw, dh, t, g, dv)
    d.text((10, y + 84), label, fill=(120, 160, 255))
    y += 108
img.save(r"D:\Dev\PlatformIO\projects\esp32s3-tft\tools\preview_seg_cmp.png")
print("ok")