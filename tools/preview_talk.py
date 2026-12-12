from PIL import Image, ImageDraw, ImageFont

W, H = 240, 320
ME = (7, 200, 96)
HER = (54, 74, 166)
FONT = ImageFont.truetype(r"C:\Windows\Fonts\msyh.ttc", 16)
MAXW = 168
LINE_H = 19


def wrap(text):
    lines, cur = [], ""
    for ch in text:
        trial = cur + ch
        if FONT.getlength(trial) > MAXW and cur:
            lines.append(cur)
            cur = ch
        else:
            cur = trial
    if cur:
        lines.append(cur)
    return lines


script = [
    (0, "你好，我是小智，有什么可以帮你？"),
    (1, "今天天气怎么样"),
    (0, "郴州今天多云，温度10度，最高11度，最低5度，湿度78%。"),
    (1, "那明天呢"),
]

img = Image.new("RGB", (W, H), (0, 0, 0))
d = ImageDraw.Draw(img)
d.text((14, 8), "小智对话", font=FONT, fill=(255, 255, 255))
st = "云端已连接"
d.text((228 - d.textlength(st, font=FONT), 11), st, font=FONT, fill=(0, 255, 255))

blocks = []
for who, t in script:
    lines = wrap(t)
    blocks.append((who, lines, len(lines) * LINE_H + 10))

y = 262
first = len(blocks)
for i in range(len(blocks) - 1, -1, -1):
    h = blocks[i][2]
    if y - h < 38:
        break
    y -= h
    first = i
    if i > 0:
        y -= 6

yy = y
for i in range(first, len(blocks)):
    who, lines, h = blocks[i]
    tw = max(d.textlength(t, font=FONT) for t in lines)
    bw = int(tw) + 14
    bx = 232 - bw if who else 8
    d.rounded_rectangle([bx, yy, bx + bw - 1, yy + h - 1], 7, fill=ME if who else HER)
    for k, t in enumerate(lines):
        d.text((bx + 7, yy + 3 + k * LINE_H), t, font=FONT, fill=(255, 255, 255))
    yy += h + 6

d.rectangle([10, 266, 229, 268], fill=(40, 60, 120))
d.rectangle([10, 266, 130, 268], fill=(0, 220, 200))
d.text((16, 284), "音量", font=FONT, fill=(190, 190, 190))
d.rounded_rectangle([56, 282, 176, 294], 6, outline=(120, 120, 120), fill=(20, 40, 80))
d.rectangle([58, 284, 118, 292], fill=(0, 255, 0))
d.text((184, 284), "5", font=FONT, fill=(255, 255, 255))
ft = "左右键调音量  短按BOOT退出"
d.text((120 - d.textlength(ft, font=FONT) / 2, 300), ft, font=FONT, fill=(80, 80, 80))

img.resize((480, 640), Image.LANCZOS).save(r"D:\Dev\PlatformIO\projects\esp32s3-tft\preview_talk.png")
print("ok")