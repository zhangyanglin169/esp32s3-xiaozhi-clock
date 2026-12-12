import io, re
P = r"D:\Dev\PlatformIO\projects\esp32s3-tft\src\main.cpp"
raw = io.open(P, encoding="utf-8", newline="").read()
crlf = "\r\n" in raw
s = raw.replace("\r\n", "\n")

new_mic = '''// 采集：先把 I2S 读到的碎片样本攒够 960 个（正好 60ms@16k）再编码。
// 之前是「读到多少就编多少」，帧长忽长忽短，云端按 60ms 解码后语速被拉歪，
// 识别出来全是乱码，这些乱码还会累积成对话历史。
static const int MIC_GATE = 260;      // 底噪门限（peak，约 -42dBFS），低于它按静音发
static int16_t micAcc[1920];
static int     micAccN = 0;

static void micPoll() {
    if (!micOn || !opEnc) return;
    size_t n = i2sMic.readBytes((char *)micBuf, sizeof(micBuf));
    int got = (int)(n / 8);                 // 32bit 立体声：每样本 8 字节
    if (got <= 0) return;
    if (got > 960) got = 960;
    int peak = 0;
    for (int i = 0; i < got; i++) {
        int32_t s = micBuf[2 * i] >> 14;
        if (s > 32767) s = 32767;
        else if (s < -32768) s = -32768;
        int a = s < 0 ? -s : s;
        if (a > peak) peak = a;
        if (micAccN < 1920) micAcc[micAccN++] = (int16_t)s;
    }
    micPeak = peak;
    // 电平：换成 dBFS 再映射，低音量也能看出跳动（-48dB → 0，-6dB → 100）
    int target = 0;
    if (micSkip > 0) {
        micSkip--;                     // 刚开麦的爆音/直流跳变，直接忽略
    } else if (peak > 50) {
        float db = 20.0f * log10f((float)peak / 32768.0f);
        target = (int)((db + 48.0f) * 100.0f / 42.0f);
        if (target < 0) target = 0;
        if (target > 100) target = 100;
    }
    if (target > micLevel) micLevel = target;                       // 上冲立刻跟上
    else micLevel -= (micLevel - target) / 5 + 1;                   // 回落柔和，避免闪烁
    if (micLevel < 0) micLevel = 0;
    if (micLevel > micHold) micHold = micLevel;                      // 峰值保持
    else if (micHold > 0) micHold -= 2;
    memmove(wave, wave + 1, sizeof(wave) - 1);
    int lv = peak >> 10;
    wave[sizeof(wave) - 1] = lv > 13 ? 13 : lv;

    if (!xzUp || !xzHelloed || uplinkMode == 0 || micAccN < 960) return;
    int framePeak = 0;
    for (int i = 0; i < 960; i++) {
        int16_t v = micAcc[i];
        pcmIn[i] = v;
        int a = v < 0 ? -v : v;
        if (a > framePeak) framePeak = a;
    }
    micAccN -= 960;
    if (micAccN > 0) memmove(micAcc, micAcc + 960, micAccN * sizeof(int16_t));

    int len;
    // 无 AEC：小智说话期间 + 说话结束后的一小段余音期，上行全部发静音帧，
    // 否则麦克风会把自己的声音录进去，云端就会“自己听见自己”，回复不停重复上一句。
    bool echoGuard = ttsPlaying || ((int32_t)(millis() - micMuteUntil) < 0);
    if (echoGuard || framePeak < MIC_GATE) {
        if (silLen <= 0) return;
        memcpy(opusBuf, silFrame, silLen);
        len = silLen;
    } else if (uplinkMode == 2) { memset(opusBuf, 0, 120); len = 120; }
    else len = opus_encode(opEnc, pcmIn, 960, opusBuf, sizeof(opusBuf));
    if (len <= 0 || !audQ) return;
    AudFrame f;
    f.len = (uint16_t)(len > 200 ? 200 : len);
    memcpy(f.data, opusBuf, f.len);
    xQueueSend(audQ, &f, 0);          // 队列满就丢帧，不阻塞采集
}
'''
m = re.search(r"// 采集 60ms → 电平 → opus 编码上传\nstatic void micPoll\(\) \{.*?\n\}\n", s, re.S)
assert m, "micPoll 未找到"
s = s[:m.start()] + new_mic + s[m.end():]
print("ok micPoll")

def rep(old, new, tag):
    global s
    assert s.count(old) == 1, (tag, s.count(old))
    s = s.replace(old, new); print("ok", tag)

# 退出对话后强制换一条新会话，别让云端把历史一直攒下去
rep('''    xzNeedAbort = true;
    Serial.println("[talk] exit");''',
'''    xzNeedAbort = true;
    xzResetMs = millis() + 1200;          // 说完就换新会话，云端不会一直累加上下文
    Serial.println("[talk] exit");''', "exitTalk")

rep("static volatile bool xzRun = false;",
    "static volatile bool xzRun = false;\nstatic uint32_t xzResetMs = 0;      // 到点强制重连，换一条干净的会话", "g")

rep('''        if (WiFi.status() == WL_CONNECTED) {
            if (!xzUp) {''',
'''        if (WiFi.status() == WL_CONNECTED) {
            if (xzResetMs && (int32_t)(millis() - xzResetMs) >= 0) {
                xzResetMs = 0;
                Serial.println("[xz] reset session");
                xzs.stop();
                xzUp = false;
                xzHelloed = false;
                xzLastTry = millis() - 7000;   // 立刻重连，不等节流
            }
            if (!xzUp) {''', "reset")

out = s.replace("\n", "\r\n") if crlf else s
io.open(P, "w", encoding="utf-8", newline="").write(out)
print("written")
