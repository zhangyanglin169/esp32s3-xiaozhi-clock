import urllib.request
from PIL import Image
u="https://aka.doubaocdn.com/s/BAHysKUjw5"
urllib.request.urlretrieve(u, r"D:\Dev\PlatformIO\projects\esp32s3-tft\shot.png")
im=Image.open(r"D:\Dev\PlatformIO\projects\esp32s3-tft\shot.png").convert("RGB")
print(im.size)
w,h=im.size
# 屏幕大致区域：照片中屏幕约 x 300..1010, y 300..1150（按 1440x1920 估算）
crop=im.crop((250,280,1080,760)).resize((830*2,480*2), Image.LANCZOS)
crop.save(r"D:\Dev\PlatformIO\projects\esp32s3-tft\shot_top.png")
print("saved")
