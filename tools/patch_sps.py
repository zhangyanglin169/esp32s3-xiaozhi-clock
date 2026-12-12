import io
P = r"D:\Dev\PlatformIO\projects\esp32s3-tft\src\main.cpp"
raw = io.open(P, encoding="utf-8", newline="").read()
crlf = "\r\n" in raw
s = raw.replace("\r\n", "\n")
def rep(old, new, tag):
    global s
    assert s.count(old) == 1, (tag, s.count(old))
    s = s.replace(old, new); print("ok", tag)

rep("static int16_t micAcc[1920];", "static volatile uint32_t micSamples = 0;   // 累计采集样本数（算真实采样率）\nstatic int16_t micAcc[1920];", "g")
rep("        if (micAccN < 1920) micAcc[micAccN++] = (int16_t)s;",
    "        micSamples++;\n        if (micAccN < 1920) micAcc[micAccN++] = (int16_t)s;", "cnt")
rep('''            Serial.printf("[hb] clock heap=%u xz=%d lv=%d peak=%d up=%u avg=%u mute=%d\\n",
                          ESP.getFreeHeap(), (int)xzUp, micLevel, micPeak, (unsigned)upFrames,
                          (unsigned)(upBytes / (upFrames ? upFrames : 1)),
                          (int)(ttsPlaying || (int32_t)(millis() - micMuteUntil) < 0));''',
'''            static uint32_t lastSmp = 0, lastSmpMs = 0;
            uint32_t sps = (ms - lastSmpMs) ? (micSamples - lastSmp) * 1000 / (ms - lastSmpMs) : 0;
            lastSmp = micSamples; lastSmpMs = ms;
            Serial.printf("[hb] clock heap=%u xz=%d lv=%d peak=%d up=%u avg=%u mute=%d sps=%u\\n",
                          ESP.getFreeHeap(), (int)xzUp, micLevel, micPeak, (unsigned)upFrames,
                          (unsigned)(upBytes / (upFrames ? upFrames : 1)),
                          (int)(ttsPlaying || (int32_t)(millis() - micMuteUntil) < 0), (unsigned)sps);''', "hb")
out = s.replace("\n", "\r\n") if crlf else s
io.open(P, "w", encoding="utf-8", newline="").write(out)
print("written")
