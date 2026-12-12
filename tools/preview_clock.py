from PIL import Image, ImageDraw

W, H = 240, 320
PANEL = (12, 18, 46)
LINE = (40, 60, 120)
SEG = [0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F]

img = Image.new("RGB", (W, H), (0, 0, 0))
d = ImageDraw.Draw(img)


def tile(x, y, w, h):
    d.rounded_rectangle([x, y, x + w - 1, y + h - 1], 8, fill=PANEL, outline=LINE)


def seg7(x, y, w, h, t, digit, c):
    if digit < 0:
        return
    s = SEG[digit]
    hh = h // 2
    r = t // 2
    hl = hh

    def rr(a, b, cw_, ch_):
        if cw_ <= 0 or ch_ <= 0:
            return
        d.rounded_rectangle([a, b, a + cw_ - 1, b + ch_ - 1], r, fill=c)

    if s & 0x01: rr(x + t // 2, y, w - t, t)
    if s & 0x40: rr(x + t // 2, y + hh - t // 2, w - t, t)
    if s & 0x08: rr(x + t // 2, y + h - t, w - t, t)
    if s & 0x20: rr(x, y + 1, t, hl)
    if s & 0x02: rr(x + w - t, y + 1, t, hl)
    if s & 0x10: rr(x, y + hh, t, hl)
    if s & 0x04: rr(x + w - t, y + hh, t, hl)


tile(6, 6, 228, 34)
d.text((14, 18), "郴州  小智太空时钟", fill=(255, 255, 255))

tile(6, 46, 228, 92)
dw, dh, th, gap, cw, cgap = 32, 64, 7, 6, 10, 7
totalW = dw * 4 + gap * 2 + cgap * 2 + cw
band = 184
x0 = 10 + (band - totalW) // 2
ty = 46 + (92 - dh) // 2
HH, MM, SS = 17, 27, 56
xs = x0
seg7(xs, ty, dw, dh, th, HH // 10, (255, 255, 255)); xs += dw + gap
seg7(xs, ty, dw, dh, th, HH % 10, (255, 255, 255)); xs += dw + cgap
cx = xs + cw // 2
for oy in (-11, 11):
    d.ellipse([cx - 4, ty + dh // 2 + oy - 4, cx + 4, ty + dh // 2 + oy + 4], fill=(255, 255, 255))
xs += cw + cgap
seg7(xs, ty, dw, dh, th, MM // 10, (255, 255, 255)); xs += dw + gap
seg7(xs, ty, dw, dh, th, MM % 10, (255, 255, 255))
sx, sy = 202, 46 + (92 - 36) // 2
seg7(sx, sy, 11, 36, 4, SS // 10, (255, 165, 0))
seg7(sx + 15, sy, 11, 36, 4, SS % 10, (255, 165, 0))

tile(6, 144, 111, 104)
tile(123, 144, 111, 104)
tile(6, 254, 228, 30)
tile(6, 290, 228, 24)

img.resize((480, 640), Image.NEAREST).save(r"D:\Dev\PlatformIO\projects\esp32s3-tft\preview_clock.png")
print("ok")