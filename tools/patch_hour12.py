# 只加 12/24 小时制：菜单第四项 + 时间换算 + NVS
import io, sys

P = r"D:\Dev\PlatformIO\projects\esp32s3-tft\src\main.cpp"
raw = io.open(P, encoding="utf-8", newline="").read()
crlf = "\r\n" in raw
s = raw.replace("\r\n", "\n")

def rep(old, new, cnt=1, tag=""):
    global s
    n = s.count(old)
    if n != cnt:
        print("!! 失败[%s] 期望 %d 处，实际 %d 处" % (tag, cnt, n)); sys.exit(1)
    s = s.replace(old, new)
    print("ok", tag)

rep("static uint8_t  menuRow = 0;",
    "static uint8_t  menuRow = 0;\nstatic uint8_t  hour12 = 0;        // 时间制式：0=24 小时 1=12 小时", 1, "global")

rep("        int h1 = timeOk ? t.tm_hour / 10 : -1, h2 = timeOk ? t.tm_hour % 10 : -1;",
    '''        int dispH = timeOk ? t.tm_hour : 0;
        bool pm = (dispH >= 12);
        if (hour12) { dispH %= 12; if (dispH == 0) dispH = 12; }
        int h1 = timeOk ? dispH / 10 : -1, h2 = timeOk ? dispH % 10 : -1;
        if (timeOk && hour12 && dispH < 10) h1 = -1;      // 12 小时制不补前导 0''', 1, "hourcalc")

rep("        int xs = x0;",
    "        int xs = x0 + (h1 < 0 ? (dw + gap) / 2 : 0);   // 前导位空出来时整块右移半格，保持视觉居中", 1, "x0")

rep("        // 秒：右侧常规粗体数字，橙色",
    '''        if (timeOk && hour12) cnRight(pm ? "下午" : "上午", 231, 74, TFT_ORANGE, F12);
        // 秒：右侧常规粗体数字，橙色''', 1, "ampm")

rep('''    spr.fillRoundRect(12, 60, 216, 198, 12, C_PANEL);
    spr.drawRoundRect(12, 60, 216, 198, 12, C_PANEL_LINE);
    cnCenter("设置", 120, 88, TFT_WHITE, F16);''',
    '''    spr.fillRoundRect(12, 58, 216, 212, 12, C_PANEL);
    spr.drawRoundRect(12, 58, 216, 212, 12, C_PANEL_LINE);
    cnCenter("设置", 120, 86, TFT_WHITE, F16);''', 1, "panel")

rep('''    bool sel = (menuRow == 0);
    if (sel) spr.drawRoundRect(22, 98, 196, 40, 8, TFT_YELLOW);
    cn("屏幕亮度", 30, 124, sel ? TFT_YELLOW : TFT_LIGHTGREY, F12);
    spr.fillRect(104, 112, 72, 13, C_PANEL_LINE);
    spr.fillRect(104, 112, 72 * bright / 100, 13, TFT_ORANGE);
    spr.drawRect(104, 112, 72, 13, C_PANEL_LINE);
    snprintf(buf, sizeof(buf), "%d%%", bright);
    cnRight(buf, 214, 124, sel ? TFT_YELLOW : C_TEXT_DIM, F12);

    sel = (menuRow == 1);
    if (sel) spr.drawRoundRect(22, 140, 196, 40, 8, TFT_YELLOW);
    cn("音量", 30, 166, sel ? TFT_YELLOW : TFT_LIGHTGREY, F12);
    spr.fillRect(104, 154, 72, 13, C_PANEL_LINE);
    spr.fillRect(104, 154, 72 * volume / 100, 13, TFT_GREEN);
    spr.drawRect(104, 154, 72, 13, C_PANEL_LINE);
    snprintf(buf, sizeof(buf), "%d%%", volume);
    cnRight(volume == 0 ? "静音" : buf, 214, 166, sel ? TFT_YELLOW : C_TEXT_DIM, F12);

    // 第三项：说话灯效开关（说话时蓝/粉闪动）
    sel = (menuRow == 2);
    if (sel) spr.drawRoundRect(22, 182, 196, 40, 8, TFT_YELLOW);
    cn("说话灯效", 30, 208, sel ? TFT_YELLOW : TFT_LIGHTGREY, F12);
    if (ledFx) {
        spr.fillCircle(174, 202, 5, tft.color565(80, 150, 255));
        cnRight("开", 214, 208, TFT_GREEN, F12);
    } else {
        spr.drawCircle(174, 202, 5, C_TEXT_DIM);
        cnRight("关", 214, 208, C_TEXT_DIM, F12);
    }

    cnCenter("短按左右键调整  长按连调", 120, 232, C_TEXT_DIM, F12);
    cnCenter("短按BOOT切换  长按BOOT保存返回", 120, 248, TFT_CYAN, F12);''',
    '''    // 四行：行距 36、行高 32
    bool sel = (menuRow == 0);
    if (sel) spr.drawRoundRect(22, 96, 196, 32, 8, TFT_YELLOW);
    cn("屏幕亮度", 30, 118, sel ? TFT_YELLOW : TFT_LIGHTGREY, F12);
    spr.fillRect(104, 105, 72, 13, C_PANEL_LINE);
    spr.fillRect(104, 105, 72 * bright / 100, 13, TFT_ORANGE);
    spr.drawRect(104, 105, 72, 13, C_PANEL_LINE);
    snprintf(buf, sizeof(buf), "%d%%", bright);
    cnRight(buf, 214, 118, sel ? TFT_YELLOW : C_TEXT_DIM, F12);

    sel = (menuRow == 1);
    if (sel) spr.drawRoundRect(22, 132, 196, 32, 8, TFT_YELLOW);
    cn("音量", 30, 154, sel ? TFT_YELLOW : TFT_LIGHTGREY, F12);
    spr.fillRect(104, 141, 72, 13, C_PANEL_LINE);
    spr.fillRect(104, 141, 72 * volume / 100, 13, TFT_GREEN);
    spr.drawRect(104, 141, 72, 13, C_PANEL_LINE);
    snprintf(buf, sizeof(buf), "%d%%", volume);
    cnRight(volume == 0 ? "静音" : buf, 214, 154, sel ? TFT_YELLOW : C_TEXT_DIM, F12);

    // 第三项：说话灯效开关（说话时蓝/粉闪动）
    sel = (menuRow == 2);
    if (sel) spr.drawRoundRect(22, 168, 196, 32, 8, TFT_YELLOW);
    cn("说话灯效", 30, 190, sel ? TFT_YELLOW : TFT_LIGHTGREY, F12);
    if (ledFx) {
        spr.fillCircle(174, 184, 5, tft.color565(80, 150, 255));
        cnRight("开", 214, 190, TFT_GREEN, F12);
    } else {
        spr.drawCircle(174, 184, 5, C_TEXT_DIM);
        cnRight("关", 214, 190, C_TEXT_DIM, F12);
    }

    // 第四项：12/24 小时制
    sel = (menuRow == 3);
    if (sel) spr.drawRoundRect(22, 204, 196, 32, 8, TFT_YELLOW);
    cn("时间制式", 30, 226, sel ? TFT_YELLOW : TFT_LIGHTGREY, F12);
    cnRight(hour12 ? "12小时" : "24小时", 214, 226, sel ? TFT_YELLOW : TFT_CYAN, F12);

    cnCenter("短按左右键调整  长按连调", 120, 250, C_TEXT_DIM, F12);
    cnCenter("短按BOOT切换  长按BOOT保存返回", 120, 264, TFT_CYAN, F12);''', 1, "menu")

rep("menuRow = (uint8_t)((menuRow + 1) % 3);", "menuRow = (uint8_t)((menuRow + 1) % 4);", 1, "cycle")

rep('''            else {                       // 灯效开关：左右任意方向都是切换
                ledFx = ledFx ? 0 : 1;
                if (!ledFx) { spkLevel = 0; ledShow(0, 0, 0); }
                Serial.printf("[menu] ledFx=%d\\n", (int)ledFx);
            }''',
    '''            else if (menuRow == 2) {     // 灯效开关：左右任意方向都是切换
                ledFx = ledFx ? 0 : 1;
                if (!ledFx) { spkLevel = 0; ledShow(0, 0, 0); }
                Serial.printf("[menu] ledFx=%d\\n", (int)ledFx);
            } else {                     // 时间制式：左右任意方向都是切换
                hour12 = hour12 ? 0 : 1;
                Serial.printf("[menu] hour12=%d\\n", (int)hour12);
            }''', 1, "keys")

rep('''    prefs.putUChar("ledp", ledFx);
    prefs.end();
    mode = MODE_CLOCK;''',
    '''    prefs.putUChar("ledp", ledFx);
    prefs.putUChar("h12", hour12);
    prefs.end();
    mode = MODE_CLOCK;''', 1, "save")

rep('''    ledFx  = prefs.getUChar("ledp", 1);
    if (ledFx > 1) ledFx = 1;''',
    '''    ledFx  = prefs.getUChar("ledp", 1);
    if (ledFx > 1) ledFx = 1;
    hour12 = prefs.getUChar("h12", 0);
    if (hour12 > 1) hour12 = 0;''', 1, "load")

rep('''    Serial.printf("[menu] saved bl=%u vol=%u led=%u\\n", bright, volume, ledFx);''',
    '''    Serial.printf("[menu] saved bl=%u vol=%u led=%u h12=%u\\n", bright, volume, ledFx, hour12);''', 1, "log")

rep('snprintf(b, sizeof(b), "亮度 %d%%，音量 %d%%，灯效%s", bright, volume, ledFx ? "开" : "关");',
    'snprintf(b, sizeof(b), "亮度 %d%%，音量 %d%%，灯效%s，%d小时制", bright, volume, ledFx ? "开" : "关", hour12 ? 12 : 24);', 1, "status")

out = s.replace("\n", "\r\n") if crlf else s
io.open(P, "w", encoding="utf-8", newline="").write(out)
print("written crlf=%s len=%d" % (crlf, len(out)))