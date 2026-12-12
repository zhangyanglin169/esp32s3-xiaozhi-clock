import io
p=r"D:\Dev\PlatformIO\projects\esp32s3-tft\src\main.cpp"
s=io.open(p,encoding="utf-8").read()
def rep(old,new,cnt=1):
    global s
    assert s.count(old)==cnt,(s.count(old),old[:60])
    s=s.replace(old,new)

rep('''static uint32_t wnHits = 0, lastWakeMs = 0, wnScans = 0;''','''static uint32_t wnHits = 0, lastWakeMs = 0, wnScans = 0;
static uint32_t wakeMuteUntil = 0;        // 开麦瞬间的直流冲击别当真
static float    wnTh = 0.42f;              // 当前判定阈值（串口 j/k 可调）''')

rep('''    wnIface->set_det_threshold(wnData, 0.42f, 1);   // 默认 0.63 对远场/合成音太严，先降一档''','''    wnIface->set_det_threshold(wnData, wnTh, 1);   // 默认 0.63 对远场音太严，默认降到 0.42''')

rep('''    wnReady = true;
    Serial.printf("[wn] ready model=%s chunk=%d rate=%d words=%d(%s) th=%.3f->%.3f heap=%u\\n",''','''    wnReady = true;
    wakeMuteUntil = millis() + 1200;
    Serial.printf("[wn] ready model=%s chunk=%d rate=%d words=%d(%s) th=%.3f->%.3f heap=%u\\n",''')

rep('''static inline void wakeFeed(int16_t v) {
    if (!wnReady) return;
    if (mode != MODE_CLOCK || ttsPlaying) { wnBufN = 0; return; }   // 对话/播报/菜单期间不跑''','''static inline void wakeFeed(int16_t v) {
    if (!wnReady) return;
    if (mode != MODE_CLOCK || ttsPlaying || (int32_t)(millis() - wakeMuteUntil) < 0) { wnBufN = 0; return; }''')

# 串口调阈值：j 降 k 升
rep('''        else if (c == 'p') { Serial.printf("[dbg] tone vol=%d\\n", (int)volume); playTestTone(); }''','''        else if (c == 'p') { Serial.printf("[dbg] tone vol=%d\\n", (int)volume); playTestTone(); }
        else if (c == 'j' || c == 'k') {   // 唤醒阈值微调：j 更灵敏 / k 更严格
            wnTh += (c == 'k') ? 0.03f : -0.03f;
            if (wnTh < 0.30f) wnTh = 0.30f;
            if (wnTh > 0.90f) wnTh = 0.90f;
            if (wnReady && wnIface && wnData) wnIface->set_det_threshold(wnData, wnTh, 1);
            Serial.printf("[wn] threshold=%.3f\\n", wnTh);
        }''')

io.open(p,"w",encoding="utf-8",newline="\r\n").write(s)
print("ok")
