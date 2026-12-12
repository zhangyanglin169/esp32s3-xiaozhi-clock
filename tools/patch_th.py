import io
p=r"D:\Dev\PlatformIO\projects\esp32s3-tft\src\main.cpp"
s=io.open(p,encoding="utf-8").read()
def rep(old,new,cnt=1):
    global s
    assert s.count(old)==cnt,(s.count(old),old[:60])
    s=s.replace(old,new)

rep('''static uint32_t wnHits = 0, lastWakeMs = 0;''','''static uint32_t wnHits = 0, lastWakeMs = 0, wnScans = 0;''')

rep('''    wnReady = true;
    Serial.printf("[wn] ready model=%s chunk=%d rate=%d heap=%u\\n", name, wnChunk, rate, ESP.getFreeHeap());''','''    int words = wnIface->get_word_num(wnData);
    char *w1 = words > 0 ? wnIface->get_word_name(wnData, 1) : nullptr;
    float th0 = wnIface->get_det_threshold(wnData, 1);
    wnIface->set_det_threshold(wnData, 0.42f, 1);   // 默认 0.63 对远场/合成音太严，先降一档
    float th1 = wnIface->get_det_threshold(wnData, 1);
    wnReady = true;
    Serial.printf("[wn] ready model=%s chunk=%d rate=%d words=%d(%s) th=%.3f->%.3f heap=%u\\n",
                  name, wnChunk, rate, words, w1 ? w1 : "", th0, th1, ESP.getFreeHeap());''')

rep('''    if (wnBufN >= wnChunk) {
        wnBufN = 0;
        if (wnIface->detect(wnData, wnBuf) > 0) wakeHit();
    }''','''    if (wnBufN >= wnChunk) {
        wnBufN = 0;
        wnScans++;
        if (wnIface->detect(wnData, wnBuf) > 0) wakeHit();
    }''')

rep('''            Serial.printf("[hb] clock heap=%u xz=%d lv=%d peak=%d up=%u avg=%u mute=%d sps=%u\\n",
                          ESP.getFreeHeap(), (int)xzUp, micLevel, micPeak, (unsigned)upFrames,
                          (unsigned)(upBytes / (upFrames ? upFrames : 1)),
                          (int)(ttsPlaying || (int32_t)(millis() - micMuteUntil) < 0), (unsigned)sps);''','''            Serial.printf("[hb] clock heap=%u xz=%d lv=%d peak=%d up=%u avg=%u mute=%d sps=%u wn=%u hit=%u\\n",
                          ESP.getFreeHeap(), (int)xzUp, micLevel, micPeak, (unsigned)upFrames,
                          (unsigned)(upBytes / (upFrames ? upFrames : 1)),
                          (int)(ttsPlaying || (int32_t)(millis() - micMuteUntil) < 0), (unsigned)sps,
                          (unsigned)wnScans, (unsigned)wnHits);''')

io.open(p,"w",encoding="utf-8",newline="\r\n").write(s)
print("ok")
