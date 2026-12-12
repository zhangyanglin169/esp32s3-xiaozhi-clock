import io
P = r"D:\Dev\PlatformIO\projects\esp32s3-tft\src\main.cpp"
raw = io.open(P, encoding="utf-8", newline="").read()
crlf = "\r\n" in raw
s = raw.replace("\r\n", "\n")
def rep(old, new, tag, cnt=1):
    global s
    assert s.count(old) == cnt, (tag, s.count(old))
    s = s.replace(old, new); print("ok", tag)

# 1) 唤醒探测状态
rep("static const int MIC_GATE = 260;", """static const int MIC_GATE = 260;
// 时钟页零上传：只有本地检测到一段够响的声音，才开一个 2.2 秒的探测窗口发上去确认唤醒词
static const int WAKE_GATE = 700;
static bool     wakeProbe = false;
static uint32_t probeStartMs = 0, speechStartMs = 0;""", "g")

# 2) 时钟页不上传（插在编码前）
rep("""    int len;
    // 无 AEC：小智说话期间 + 说话结束后的一小段余音期，上行全部发静音帧，""",
"""    // 时钟页默认一个字节都不传：只跑本地能量检测，攒够 250ms 够响的声音才开探测窗口
    bool talking = (mode == MODE_TALK) || xzReqEnter;
    if (!talking) {
        if (framePeak >= WAKE_GATE) {
            if (!speechStartMs) speechStartMs = millis();
            if (!wakeProbe && millis() - speechStartMs >= 250) {
                wakeProbe = true;
                probeStartMs = millis();
                if (xzUp && xzHelloed) xzSendTxt("{\\"type\\":\\"listen\\",\\"state\\":\\"start\\",\\"mode\\":\\"auto\\"}");
                Serial.printf("[wake] probe start peak=%d\\n", framePeak);
            }
        } else {
            speechStartMs = 0;
        }
        if (wakeProbe && millis() - probeStartMs > 2200) {
            wakeProbe = false;
            Serial.println("[wake] probe end");
        }
        if (!wakeProbe) return;
    }

    int len;
    // 无 AEC：小智说话期间 + 说话结束后的一小段余音期，上行全部发静音帧，""", "clockgate")

# 3) 上电不再常开会话
rep("""            audioBegin();
            xzSendTxt("{\\"type\\":\\"listen\\",\\"state\\":\\"start\\",\\"mode\\":\\"auto\\"}");
            Serial.println("[xz] listen start (auto)");""",
"""            audioBegin();
            if (mode == MODE_TALK) {
                xzSendTxt("{\\"type\\":\\"listen\\",\\"state\\":\\"start\\",\\"mode\\":\\"auto\\"}");
                Serial.println("[xz] listen start (talk)");
            } else {
                Serial.println("[xz] ready (clock: local wake, no uplink)");
            }""", "hello")

# 4) 去掉空闲期定时重开倾听（那会一直上传，白耗额度）
rep("""    // 时钟页长时间没人说话，服务端会静默结束倾听：定期重开一轮，保证“你好小智”还听得见
    static uint32_t lastRearmMs = 0;
    if (mode == MODE_CLOCK && !ttsPlaying &&
        (int32_t)(millis() - lastTalkActMs) > 25000 && millis() - lastRearmMs > 25000) {
        lastRearmMs = millis();
        xzSendTxt("{\\"type\\":\\"listen\\",\\"state\\":\\"start\\",\\"mode\\":\\"auto\\"}");
        Serial.println("[xz] re-arm listen (idle)");
    }
""", "", "noRearm")

# 5) 打断后只在对话页重开倾听
rep("""    } else if (xzAbortMs && millis() - xzAbortMs > 1500) {
        xzAbortMs = 0;
        if (xzUp && xzHelloed) xzSendTxt("{\\"type\\":\\"listen\\",\\"state\\":\\"start\\",\\"mode\\":\\"auto\\"}");
    }""",
"""    } else if (xzAbortMs && millis() - xzAbortMs > 1500) {
        xzAbortMs = 0;
        if (mode == MODE_TALK && xzUp && xzHelloed) xzSendTxt("{\\"type\\":\\"listen\\",\\"state\\":\\"start\\",\\"mode\\":\\"auto\\"}");
    }""", "abortRearm")

# 6) 进/退对话页清探测状态
rep("""static void enterTalk() {
    mode = MODE_TALK;""", """static void enterTalk() {
    mode = MODE_TALK;
    wakeProbe = false; speechStartMs = 0;""", "enterTalk")

rep("""static void exitTalk() {
    mode = MODE_CLOCK;""", """static void exitTalk() {
    mode = MODE_CLOCK;
    wakeProbe = false; speechStartMs = 0;""", "exitTalk")

out = s.replace("\n", "\r\n") if crlf else s
io.open(P, "w", encoding="utf-8", newline="").write(out)
print("written")
