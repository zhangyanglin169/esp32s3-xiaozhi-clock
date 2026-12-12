import io
p=r"D:\Dev\PlatformIO\projects\esp32s3-tft\src\main.cpp"
s=io.open(p,encoding="utf-8").read()
def rep(old,new,cnt=1):
    global s
    assert s.count(old)==cnt, (s.count(old), old[:60])
    s=s.replace(old,new)

# 1) 头文件
rep('#include "secrets.h"', '#include "secrets.h"\n#include "esp_wn_iface.h"\n#include "esp_wn_models.h"\n#include "model_path.h"')

# 2) 去掉老的探测窗口变量
old = '''static const int MIC_GATE = 260;
// 时钟页零上传：只有本地检测到一段够响的声音，才开一个 2.2 秒的探测窗口发上去确认唤醒词
static const int WAKE_GATE = 700;
static bool     wakeProbe = false;
static uint32_t probeStartMs = 0, speechStartMs = 0;      // 底噪门限（peak，约 -42dBFS），低于它按静音发
static volatile uint32_t micSamples = 0;   // 累计采集样本数（算真实采样率）'''
new = '''static const int MIC_GATE = 260;   // 底噪门限（peak，约 -42dBFS），低于它按静音发
static volatile uint32_t micSamples = 0;   // 累计采集样本数（算真实采样率）'''
rep(old,new)

# 3) 插入 WakeNet 代码块（放在 micPoll 前面）
anchor = 'static void micPoll() {'
wn = '''// ---------------- 离线唤醒：esp-sr WakeNet9（你好小智） ----------------
// 模型取自本机原厂固件的 model 分区（wn9_nihaoxiaozhi_tts / wakenet9l），
// 烧到 flash 的 model 分区后由 esp-sr 直接 mmap，识别全程不联网、不耗额度。
static srmodel_list_t       *wnModels = nullptr;
static const esp_wn_iface_t *wnIface  = nullptr;
static model_iface_data_t   *wnData   = nullptr;
static bool     wnReady = false;
static int      wnChunk = 0;
static uint32_t wnHits = 0, lastWakeMs = 0;
static int16_t  wnBuf[1024];
static int      wnBufN = 0;

static bool wakeBegin() {
    wnModels = esp_srmodel_init("model");
    if (!wnModels || wnModels->num <= 0) { Serial.println("[wn] model partition missing"); return false; }
    Serial.printf("[wn] models=%d\\n", wnModels->num);
    for (int i = 0; i < wnModels->num; i++) {
        char *nm = wnModels->model_name[i];
        char *wd = nm ? esp_srmodel_get_wake_words(wnModels, nm) : nullptr;
        Serial.printf("[wn]  - %s (%s)\\n", nm ? nm : "?", wd ? wd : "");
    }
    char *name = esp_srmodel_filter(wnModels, ESP_WN_PREFIX, "nihaoxiaozhi");
    if (!name) name = esp_srmodel_filter(wnModels, ESP_WN_PREFIX, nullptr);
    if (!name) { Serial.println("[wn] no wakenet in pack"); return false; }
    wnIface = esp_wn_handle_from_name(name);
    if (!wnIface) { Serial.printf("[wn] iface null for %s\\n", name); return false; }
    wnData = wnIface->create(name, DET_MODE_90);
    if (!wnData) wnData = wnIface->create(name, DET_MODE_95);
    if (!wnData) { Serial.printf("[wn] create failed %s heap=%u\\n", name, ESP.getFreeHeap()); return false; }
    wnChunk = wnIface->get_samp_chunksize(wnData);
    int rate = wnIface->get_samp_rate(wnData);
    if (wnChunk <= 0 || wnChunk > (int)(sizeof(wnBuf) / sizeof(wnBuf[0]))) {
        Serial.printf("[wn] bad chunk=%d\\n", wnChunk);
        return false;
    }
    wnReady = true;
    Serial.printf("[wn] ready model=%s chunk=%d rate=%d heap=%u\\n", name, wnChunk, rate, ESP.getFreeHeap());
    return true;
}

static void wakeReset() {
    wnBufN = 0;
    if (wnReady && wnIface && wnData) wnIface->clean(wnData);
}

// 命中后只置请求，界面切换留给 loop（mode 只由 loop 改）
static void wakeHit() {
    uint32_t now = millis();
    if (mode != MODE_CLOCK || ttsPlaying || xzReqEnter) return;
    if (wnHits && now - lastWakeMs < 1500) return;      // 防连击
    lastWakeMs = now;
    wnHits++;
    strncpy(pendingUserTxt, "你好小智", sizeof(pendingUserTxt) - 1);
    pendingUserTxt[sizeof(pendingUserTxt) - 1] = 0;
    xzReqEnter = true;
    Serial.printf("[wn] WAKE hit=%u peak=%d heap=%u\\n", (unsigned)wnHits, micPeak, ESP.getFreeHeap());
}

static inline void wakeFeed(int16_t v) {
    if (!wnReady) return;
    if (mode != MODE_CLOCK || ttsPlaying) { wnBufN = 0; return; }   // 对话/播报/菜单期间不跑
    wnBuf[wnBufN++] = v;
    if (wnBufN >= wnChunk) {
        wnBufN = 0;
        if (wnIface->detect(wnData, wnBuf) > 0) wakeHit();
    }
}

'''
rep(anchor, wn+anchor)

# 4) 采样循环里喂样本
rep('''        micSamples++;
        if (micAccN < 1920) micAcc[micAccN++] = (int16_t)s;''',
'''        micSamples++;
        if (micAccN < 1920) micAcc[micAccN++] = (int16_t)s;
        wakeFeed((int16_t)s);''')

# 5) 时钟页零上传：改成只看 mode
old = '''    // 时钟页默认一个字节都不传：只跑本地能量检测，攒够 250ms 够响的声音才开探测窗口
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
    }'''
new = '''    // 时钟页一个字节都不传：唤醒完全由本地 WakeNet 判定，只有进了对话页才上传声音
    if (mode != MODE_TALK) return;'''
rep(old,new)

# 6) enterTalk / exitTalk 里的旧探测变量
rep('''    mode = MODE_TALK;
    wakeProbe = false; speechStartMs = 0;''','''    mode = MODE_TALK;
    wakeReset();''')
rep('''    mode = MODE_CLOCK;
    wakeProbe = false; speechStartMs = 0;''','''    mode = MODE_CLOCK;
    wakeReset();''')

# 7) setup 里初始化 WakeNet
rep('''    micBegin();
    audioBegin();''','''    micBegin();
    audioBegin();
    wakeBegin();          // 离线唤醒：本地 WakeNet9，识别“你好小智”不发一个字节''')

io.open(p,"w",encoding="utf-8",newline="\r\n").write(s)
print("main.cpp patched, size", len(s))

