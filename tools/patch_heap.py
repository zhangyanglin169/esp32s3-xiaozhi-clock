import io
p=r"D:\Dev\PlatformIO\projects\esp32s3-tft\src\main.cpp"
s=io.open(p,encoding="utf-8").read()
def rep(old,new,cnt=1):
    global s
    assert s.count(old)==cnt,(s.count(old),old[:50])
    s=s.replace(old,new)
# WakeNet 常驻后堆只剩 58KB，TLS 握手分配不出来：把三个大栈任务收紧，腾出约 26KB
rep('xTaskCreatePinnedToCore(audTaskBody, "audEnc", 32768,','xTaskCreatePinnedToCore(audTaskBody, "audEnc", 20480,')
rep('xTaskCreatePinnedToCore(playTaskBody, "audPlay", 32768,','xTaskCreatePinnedToCore(playTaskBody, "audPlay", 20480,')
rep('xTaskCreatePinnedToCore(xzTaskBody, "xzLink", 12288,','xTaskCreatePinnedToCore(xzTaskBody, "xzLink", 10240,')
rep('Serial.printf("[boot] rst=%d heap=%u\\n", (int)esp_reset_reason(), ESP.getFreeHeap());',
    'Serial.printf("[boot] rst=%d heap=%u psram=%u\\n", (int)esp_reset_reason(), ESP.getFreeHeap(), (unsigned)ESP.getPsramSize());')
io.open(p,"w",encoding="utf-8",newline="\r\n").write(s)
print("ok")
