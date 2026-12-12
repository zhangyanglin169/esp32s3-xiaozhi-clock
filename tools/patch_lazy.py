import io
p=r"D:\Dev\PlatformIO\projects\esp32s3-tft\src\main.cpp"
s=io.open(p,encoding="utf-8").read()
def rep(old,new,cnt=1):
    global s
    assert s.count(old)==cnt,(s.count(old),old[:60])
    s=s.replace(old,new)

# 栈恢复（opus 编码 20KB 会踩栈，实测 Stack canary）
rep('xTaskCreatePinnedToCore(audTaskBody, "audEnc", 20480,','xTaskCreatePinnedToCore(audTaskBody, "audEnc", 32768,')
rep('xTaskCreatePinnedToCore(playTaskBody, "audPlay", 20480,','xTaskCreatePinnedToCore(playTaskBody, "audPlay", 32768,')
rep('xTaskCreatePinnedToCore(xzTaskBody, "xzLink", 10240,','xTaskCreatePinnedToCore(xzTaskBody, "xzLink", 12288,')

# 1) 线程安全：wakenet 只占时钟页，进对话前销毁
rep('''static bool     wnReady = false;''','''static bool     wnReady = false;
static uint32_t wakeRebuildMs = 0;''')

rep('''static void wakeReset() {
    wnBufN = 0;
    if (wnReady && wnIface && wnData) wnIface->clean(wnData);
}''','''static void wakeReset() {
    wnBufN = 0;
    if (wnReady && wnIface && wnData) wnIface->clean(wnData);
}

// 进对话前先释放模型（约 23KB），否则 TLS 握手分配不出内存；退出后再重建
static void wakeStop() {
    wnBufN = 0;
    if (wnData && wnIface) wnIface->destroy(wnData);
    wnData = nullptr;
    wnReady = false;
}''')

# 2) 懒连接：时钟页不建 WS
rep('''static volatile bool xzRun = false;''','''static volatile bool xzRun = false;
static volatile bool xzWant = false;   // 只有要对话时才连云端，时钟页不占 TLS 内存''')
rep('''            if (!xzUp) {
                if (millis() - xzLastTry > 8000) { xzLastTry = millis(); xzConnect(); }''','''            if (!xzUp) {
                if (xzWant && millis() - xzLastTry > 8000) { xzLastTry = millis(); xzConnect(); }''')

# 3) enterTalk：销毁 wakenet + 请求连接
rep('''    mode = MODE_TALK;
    wakeReset();''','''    mode = MODE_TALK;
    wakeStop();                  // 把 ~23KB 让给 TLS
    xzWant = true;
    xzLastTry = millis() - 9000; // 立刻连，别等节流''')

# 4) exitTalk：断开 + 稍后重建 wakenet
rep('''    mode = MODE_CLOCK;
    wakeReset();
    ttsPlaying = false;''','''    mode = MODE_CLOCK;
    xzWant = false;
    wakeReset();
    wakeRebuildMs = millis() + 2500;   // 等云端连接彻底关掉再重建模型
    ttsPlaying = false;''')

# 5) loop 里按需重建
rep('''void loop() {
    uint32_t ms = millis();''','''void loop() {
    uint32_t ms = millis();

    // 对话结束 → 断链 → 重建离线唤醒模型（和 TLS 不同时占内存）
    if (wakeRebuildMs && mode == MODE_CLOCK && (int32_t)(ms - wakeRebuildMs) >= 0) {
        wakeRebuildMs = 0;
        if (!wnReady) wakeBegin();
    }''')

# 6) 天气改明文 HTTP，时钟页彻底不需要 TLS
rep('"https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f"',
    '"http://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f"')
rep('''    WiFiClientSecure client;
    client.setInsecure();
    client.setTimeout(10);
    HTTPClient http;''','''    WiFiClient client;                 // 明文 HTTP：省下 TLS 那 40 多 KB
    client.setTimeout(10);
    HTTPClient http;''')

io.open(p,"w",encoding="utf-8",newline="\r\n").write(s)
print("ok")
