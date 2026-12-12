import io
P = r"D:\Dev\PlatformIO\projects\esp32s3-tft\src\main.cpp"
raw = io.open(P, encoding="utf-8", newline="").read()
crlf = "\r\n" in raw
s = raw.replace("\r\n", "\n")
def rep(old, new, tag):
    global s
    assert s.count(old) == 1, (tag, s.count(old))
    s = s.replace(old, new); print("ok", tag)

rep("static volatile uint32_t upFrames = 0;   // 已成功发出的上行语音帧数（诊断用）",
    "static volatile uint32_t upFrames = 0;   // 已成功发出的上行语音帧数（诊断用）\nstatic volatile uint32_t upBytes  = 0;   // 上行字节数（算平均包长，判断发的是语音还是静音）", "g")

rep("                        if (xzUp && xzHelloed) { xzSendFrame(0x2, f.data, f.len); upFrames++; }",
    "                        if (xzUp && xzHelloed) { xzSendFrame(0x2, f.data, f.len); upFrames++; upBytes += f.len; }", "cnt")

rep('''            Serial.printf("[hb] clock heap=%u xz=%d lv=%d peak=%d up=%u\\n",
                          ESP.getFreeHeap(), (int)xzUp, micLevel, micPeak, (unsigned)upFrames);''',
    '''            Serial.printf("[hb] clock heap=%u xz=%d lv=%d peak=%d up=%u avg=%u mute=%d\\n",
                          ESP.getFreeHeap(), (int)xzUp, micLevel, micPeak, (unsigned)upFrames,
                          (unsigned)(upBytes / (upFrames ? upFrames : 1)),
                          (int)(ttsPlaying || (int32_t)(millis() - micMuteUntil) < 0));''', "hb")
out = s.replace("\n", "\r\n") if crlf else s
io.open(P, "w", encoding="utf-8", newline="").write(out)
print("written")
