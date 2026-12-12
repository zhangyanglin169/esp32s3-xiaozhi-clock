# 七段接头方案对比：直缝(touching) / 1px 搭接(closed corner)
from PIL import Image, ImageDraw

SEG = [0x3F,0x06,0x5B,0x4F,0x66,0x6D,0x7D,0x07,0x7F,0x6F]
img = Image.new("RGB", (700, 420), (6, 10, 26))
d = ImageDraw.Draw(img)

def seg7(x, y, w, h, t, vg, ov, dv, c=(255, 255, 255)):
    """vg=竖段与横段之间的纵向间隙; ov=横段两端向竖段方向多伸出多少(0=刚好相接)"""
    s = SEG[dv]; hh = h // 2
    hx, hw = x + t - ov, w - 2 * (t - ov)
    vy1, vh1 = y + t + vg, hh - t - vg
    vy2 = y + hh + 1
    vh2 = h - t - vg - vy2 + y
    def R(a, b, cw, ch): d.rectangle([a, b, a + cw - 1, b + ch - 1], fill=c)
    if s & 0x01: R(hx, y, hw, t)
    if s & 0x40: R(hx, y + hh - t // 2, hw, t)
    if s & 0x08: R(hx, y + h - t, hw, t)
    if s & 0x20: R(x, vy1, t, vh1)
    if s & 0x10: R(x, vy2, t, vh2)
    if s & 0x02: R(x + w - t, vy1, t, vh1)
    if s & 0x04: R(x + w - t, vy2, t, vh2)

cases = [("V1 相接 ov0", 0), ("V2 搭接1px ov1", 1), ("V3 搭接2px ov2", 2)]
x = 20
for label, ov in cases:
    for i, dv in enumerate([1, 2, 8, 0]):
        seg7(x + i * 55, 40, 32, 66, 8, 1, ov, dv)
    d.text((x, 130), label, fill=(120, 160, 255))
    x += 220
img.resize((1400, 840), Image.NEAREST).save(r"D:\Dev\PlatformIO\projects\esp32s3-tft\tools\preview_join.png")
print("ok")