import io
P = r"D:\Dev\PlatformIO\projects\esp32s3-tft\src\main.cpp"
raw = io.open(P, encoding="utf-8", newline="").read()
crlf = "\r\n" in raw
s = raw.replace("\r\n", "\n")
def rep(old, new, tag):
    global s
    assert s.count(old) == 1, (tag, s.count(old))
    s = s.replace(old, new); print("ok", tag)

rep("""    talkDirty = true;
    Serial.println("[talk] enter");""",
"""    talkDirty = true;
    // 云端长时间没有交互会静默结束倾听，进对话页时重新开一轮，避免“说话没反应”
    if (xzUp && xzHelloed) {
        xzSendTxt("{\\"type\\":\\"listen\\",\\"state\\":\\"start\\",\\"mode\\":\\"auto\\"}");
        Serial.println("[xz] re-arm listen (talk)");
    }
    Serial.println("[talk] enter");""", "enterTalk")

rep("""    } else if (xzAbortMs && millis() - xzAbortMs > 1500) {
        xzAbortMs = 0;
        if (xzUp && xzHelloed) xzSendTxt("{\\"type\\":\\"listen\\",\\"state\\":\\"start\\",\\"mode\\":\\"auto\\"}");
    }""",
"""    } else if (xzAbortMs && millis() - xzAbortMs > 1500) {
        xzAbortMs = 0;
        if (xzUp && xzHelloed) xzSendTxt("{\\"type\\":\\"listen\\",\\"state\\":\\"start\\",\\"mode\\":\\"auto\\"}");
    }
    // 时钟页长时间没人说话，服务端会静默结束倾听：定期重开一轮，保证“你好小智”还听得见
    static uint32_t lastRearmMs = 0;
    if (mode == MODE_CLOCK && !ttsPlaying &&
        (int32_t)(millis() - lastTalkActMs) > 25000 && millis() - lastRearmMs > 25000) {
        lastRearmMs = millis();
        xzSendTxt("{\\"type\\":\\"listen\\",\\"state\\":\\"start\\",\\"mode\\":\\"auto\\"}");
        Serial.println("[xz] re-arm listen (idle)");
    }""", "idle rearm")

out = s.replace("\n", "\r\n") if crlf else s
io.open(P, "w", encoding="utf-8", newline="").write(out)
print("written")
