/*
 * ESP32-S3 小智太空时钟（全中文版）
 * 屏幕：2.4" ST7789 240x320（MOSI=47 SCLK=21 CS=41 DC=40 RST=45 BL=42 PWM 调光）
 * 时间：NTP（UTC+8）  天气：Open-Meteo（郴州，每10分钟刷新）
 *
 * 操作：
 *   短按 BOOT      ：进入 / 退出「小智对话」
 *   长按 BOOT      ：进入「设置」二级菜单（屏幕亮度 / 音量）
 *   左键  GPIO38   ：音量加（设置里=调高）
 *   右键  GPIO39   ：音量减（设置里=调低）
 */

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <TFT_eSPI.h>
#include <U8g2_for_TFT_eSPI.h>
#include <ArduinoJson.h>
#include <ESP_I2S.h>
#include <Preferences.h>
#include <WiFiClientSecure.h>
#include <mbedtls/base64.h>
#include <opus.h>
#include <time.h>
#include <math.h>
#include "secrets.h"
#include "esp_wn_iface.h"
#include "esp_wn_models.h"
#include "model_path.h"

TFT_eSPI tft = TFT_eSPI();
TFT_eSprite spr(&tft);
U8g2_for_TFT_eSPI u8f;
Preferences prefs;

// ---------------- 引脚 / 配置 ----------------
static const int PIN_KEY_L = 38;   // 左侧按键（实测）
static const int PIN_KEY_R = 39;   // 右侧按键（实测）
static const int PIN_BOOT  = 0;
static const int MIC_SCK = 5, MIC_WS = 4, MIC_DIN = 6;   // INMP441
static const int SPK_BCLK = 15, SPK_LRCK = 16, SPK_DOUT = 7;   // MAX98357A

static const float LATITUDE  = 25.77f;
static const float LONGITUDE = 113.03f;
static const long  TZ_OFFSET = 8 * 3600;
static const uint32_t WEATHER_INTERVAL_MS = 10UL * 60UL * 1000UL;

// ---------------- 配色 ----------------
#define C_SUIT       0xDF7D
#define C_SUIT_SHADE 0xB5B6
#define C_VISOR      0x0922
#define C_EYE        tft.color565(0, 255, 216)
#define C_EYE_GLOW   tft.color565(0, 110, 96)
#define C_PANEL      tft.color565(12, 18, 46)
#define C_PANEL_LINE tft.color565(40, 60, 120)
#define C_TEXT_DIM   0x7BEF
#define C_EARTH_SEA  tft.color565(20, 80, 200)
#define C_EARTH_LAND tft.color565(40, 160, 90)

// ---------------- 状态 ----------------
enum UiMode : uint8_t { MODE_CLOCK, MODE_MENU, MODE_TALK };
static volatile UiMode mode = MODE_CLOCK;

struct WeatherData {
    bool  valid = false;
    float temp  = NAN, tmax = NAN, tmin = NAN;
    int   rh = -1, code = -1;
    char  updated[8] = "--:--";
} wx;

static uint8_t  bright = 60;       // 1..100（百分比）
static uint8_t  volume = 70;       // 0..100（百分比）
static uint8_t  ledFx  = 1;        // 板载灯效开关：1=开 0=关

static uint8_t  menuRow = 0;
static uint8_t  hour12 = 0;        // 时间制式：0=24 小时 1=12 小时
static uint32_t lastWeatherMs = 0, nextBlinkMs = 0, blinkEndMs = 0, happyUntilMs = 0;
static uint32_t lastFrameMs = 0, toastUntilMs = 0, menuIdleMs = 0, talkEnterMs = 0;
// 唤醒 / 退出：语音任务只置请求，界面切换由 loop 做（mode 只由 loop 改）
static volatile bool     xzReqEnter = false;
static volatile bool     xzReqExit  = false;
static volatile uint32_t lastTalkActMs = 0;   // 最近一次对话活动（stt/tts/音频帧）
static char pendingUserTxt[120] = {0};
static bool     wifiOk = false;
static char     toastText[32] = {0};

// ---------------- 中文字体 ----------------
static const uint8_t *F12 = u8g2_font_wqy12_t_gb2312;
static const uint8_t *F16 = u8g2_font_wqy16_t_gb2312;

// y 为文字基线
static void cn(const char *txt, int x, int y, uint16_t color, const uint8_t *font = nullptr) {
    u8f.setFont(font ? font : F12);
    u8f.setFontMode(1);          // 必须在 setFont 之后：库里的 setFont 会把模式重置成 0(不透明)
    u8f.setForegroundColor(color);
    u8f.setCursor(x, y);
    u8f.print(txt);
}
static void cnCenter(const char *txt, int cx, int y, uint16_t color, const uint8_t *font = nullptr) {
    u8f.setFont(font ? font : F12);
    int w = u8f.getUTF8Width(txt);
    cn(txt, cx - w / 2, y, color, font);
}
static void cnRight(const char *txt, int rx, int y, uint16_t color, const uint8_t *font = nullptr) {
    u8f.setFont(font ? font : F12);
    int w = u8f.getUTF8Width(txt);
    cn(txt, rx - w, y, color, font);
}
// 加粗（右移 1px 重画一次）
static void cnBold(const char *txt, int x, int y, uint16_t color, const uint8_t *font = nullptr) {
    cn(txt, x, y, color, font);
    cn(txt, x + 1, y, color, font);
}
static void cnCenterBold(const char *txt, int cx, int y, uint16_t color, const uint8_t *font = nullptr) {
    u8f.setFont(font ? font : F12);
    int w = u8f.getUTF8Width(txt);
    cnBold(txt, cx - w / 2, y, color, font);
}

static void showToast(const char *fmt, int v) {
    snprintf(toastText, sizeof(toastText), fmt, v);
    toastUntilMs = millis() + 1600;
}

// ---------------- 星空 / 背景 ----------------
struct Star { int16_t x, y; uint8_t r, phase; };
static Star stars[46];

static void initStars() {
    uint32_t seed = 20261210u;
    for (auto &st : stars) {
        seed = seed * 1664525u + 1013904223u; st.x = (seed >> 8) % 240;
        seed = seed * 1664525u + 1013904223u; st.y = 8 + (seed >> 8) % 210;
        seed = seed * 1664525u + 1013904223u; st.r = 1 + (seed >> 16) % 2;
        st.phase = (uint8_t)(seed >> 8);
    }
}

static void drawBackdrop(uint32_t ms) {
    for (int y = 0; y < 320; y += 8) {
        int t = y * 31 / 319;
        spr.fillRect(0, y, 240, 8, tft.color565(16 - t * 15 / 31, 6 - t * 2 / 31, 38 - t * 34 / 31));
    }
    for (auto &st : stars) {
        float tw = 0.4f + 0.6f * fabsf(sinf(ms * 0.001f + st.phase));
        spr.fillCircle(st.x, st.y, st.r, tft.color565((int)(200 * tw), (int)(210 * tw), 255));
    }
}

// ---------------- 地球 / 天气图标 ----------------
static void drawEarth(int cx, int cy, int r) {
    spr.fillCircle(cx, cy, r, C_EARTH_SEA);
    spr.fillCircle(cx - r / 3, cy - r / 4, r / 3, C_EARTH_LAND);
    spr.fillCircle(cx + r / 4, cy + r / 3, r / 4, C_EARTH_LAND);
    spr.fillCircle(cx + r / 3, cy - r / 3, r / 6, C_EARTH_LAND);
    spr.drawCircle(cx, cy, r, tft.color565(90, 150, 255));
    spr.drawArc(cx, cy, r - 3, r - 6, 200, 260, tft.color565(160, 200, 255), TFT_BLACK);
}

static void drawSun(int cx, int cy) {
    spr.fillCircle(cx, cy, 11, TFT_YELLOW);
    for (int a = 0; a < 360; a += 45)
        spr.fillCircle(cx + cosf(a * PI / 180.0f) * 17, cy + sinf(a * PI / 180.0f) * 17, 2, TFT_YELLOW);
}
static void drawCloud(int cx, int cy, uint16_t c) {
    spr.fillCircle(cx - 8, cy + 2, 8, c);
    spr.fillCircle(cx, cy - 3, 10, c);
    spr.fillCircle(cx + 9, cy + 2, 8, c);
    spr.fillRoundRect(cx - 15, cy + 2, 30, 10, 4, c);
}
static void drawWeatherIcon(int cx, int cy, int code) {
    if (code < 0) { spr.drawCircle(cx, cy, 12, C_TEXT_DIM); return; }
    if (code == 0) { drawSun(cx, cy); return; }
    if (code <= 2) { drawSun(cx + 6, cy - 6); drawCloud(cx - 4, cy + 4, tft.color565(220, 225, 235)); return; }
    if (code == 3) { drawCloud(cx, cy, tft.color565(170, 178, 195)); return; }
    if (code == 45 || code == 48) {
        for (int i = 0; i < 3; i++) spr.fillRoundRect(cx - 16, cy - 6 + i * 6, 32, 3, 1, C_TEXT_DIM);
        return;
    }
    bool snow = (code >= 71 && code <= 77) || code == 85 || code == 86;
    bool thunder = code >= 95;
    drawCloud(cx, cy - 4, tft.color565(190, 198, 212));
    if (snow) {
        for (int i = 0; i < 3; i++) spr.fillCircle(cx - 10 + i * 10, cy + 12, 2, TFT_WHITE);
    } else {
        for (int i = 0; i < 3; i++) spr.fillRoundRect(cx - 10 + i * 9, cy + 7, 2, 9, 1, tft.color565(90, 170, 255));
    }
    if (thunder) spr.fillTriangle(cx + 2, cy + 6, cx + 10, cy + 6, cx + 2, cy + 16, TFT_YELLOW);
}
static const char *wmoText(int code) {
    if (code < 0)                 return "--";
    if (code == 0)                return "晴";
    if (code <= 2)                return "多云";
    if (code == 3)                return "阴";
    if (code == 45 || code == 48) return "雾";
    if (code <= 67)               return "雨";
    if (code <= 77)               return "雪";
    if (code <= 86)               return "阵雨";
    return "雷雨";
}

// ---------------- 太空人 + 小智眼睛 ----------------
static void capsule(int x0, int y0, int x1, int y1, int r, uint16_t c) {
    int steps = max(abs(x1 - x0), abs(y1 - y0)) / 2 + 1;
    for (int i = 0; i <= steps; i++) {
        float t = (float)i / steps;
        spr.fillCircle(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, r, c);
    }
}

// 可缩放版：以头盔中心为基准
static void drawAstronautS(int hx, int hy, float s, uint32_t ms) {
    auto X = [&](float dx) { return (int)(hx + dx * s); };
    auto Y = [&](float dy) { return (int)(hy + (dy + 30) * s); };
    auto R = [&](float r)  { return (int)(r * s); };
    spr.fillRoundRect(X(-30), Y(-6), R(60), R(52), R(14), C_SUIT_SHADE);
    capsule(X(-12), Y(44), X(-22), Y(66), R(7), C_SUIT);
    capsule(X(12), Y(44), X(20), Y(64), R(7), C_SUIT);
    spr.fillRoundRect(X(-24), Y(2), R(48), R(46), R(14), C_SUIT);
    spr.fillRoundRect(X(-12), Y(12), R(24), R(16), R(5), tft.color565(60, 70, 95));
    // 胸口两个指示灯：每秒左右交替亮起（亮点换边，暗的那颗只留一点余色）
    bool leftOn = ((ms / 1000) & 1) == 0;
    uint16_t cL = leftOn ? C_EYE : tft.color565(0, 80, 70);
    uint16_t cR = leftOn ? tft.color565(95, 48, 0) : TFT_ORANGE;
    spr.fillCircle(X(-5), Y(20), leftOn ? 3 : 2, cL);
    spr.fillCircle(X(5), Y(20), leftOn ? 2 : 3, cR);
    capsule(X(-22), Y(12), X(-38), Y(32), R(7), C_SUIT);
    capsule(X(22), Y(12), X(36), Y(-4), R(7), C_SUIT);
    spr.fillCircle(X(-38), Y(32), R(7), C_SUIT_SHADE);
    spr.fillCircle(X(36), Y(-4), R(7), C_SUIT_SHADE);
    spr.fillCircle(hx, hy, R(35), C_SUIT);
    spr.drawCircle(hx, hy, R(35), C_SUIT_SHADE);
    spr.fillCircle(hx, hy, R(28), C_VISOR);
    spr.drawArc(hx, hy, R(24), R(20), 120, 165, tft.color565(40, 60, 100), TFT_BLACK);

    bool happy = ms < happyUntilMs;
    bool blink = ms < blinkEndMs;
    float lookX = sinf(ms * 0.00037f) * 4.0f;
    float lookY = cosf(ms * 0.00029f) * 2.0f;
    for (int side = -1; side <= 1; side += 2) {
        int ex = X(side * 11 + lookX);
        int ey = Y(-32 + lookY);
        if (happy) {
            spr.fillCircle(ex, ey + R(3), R(6), C_EYE);
            spr.fillCircle(ex, ey + R(6), R(6), C_VISOR);
        } else if (blink) {
            spr.fillRoundRect(ex - R(6), ey, R(12), 2, 1, C_EYE);
        } else {
            spr.fillRoundRect(ex - R(6), ey - R(9), R(12), R(18), R(6), C_EYE_GLOW);
            spr.fillRoundRect(ex - R(4), ey - R(8), R(8), R(16), R(4), C_EYE);
        }
    }
}

// 磁贴底板
static void tile(int x, int y, int w, int h) {
    spr.fillRoundRect(x, y, w, h, 8, C_PANEL);
    spr.drawRoundRect(x, y, w, h, 8, C_PANEL_LINE);
}

// 七段数码管：画一位数字（d<0 表示不画）
static void seg7(int x, int y, int w, int h, int t, int d, uint16_t c) {
    if (d < 0 || d > 9) return;
    static const uint8_t SEG[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    uint8_t s = SEG[d];
    int hh = h / 2;
    int r = t / 2;
    int hl = hh;                     // 竖段贯通到中线，避免中间出现断缝
    if (s & 0x01) spr.fillRoundRect(x + t / 2, y, w - t, t, r, c);                    // a
    if (s & 0x40) spr.fillRoundRect(x + t / 2, y + hh - t / 2, w - t, t, r, c);       // g
    if (s & 0x08) spr.fillRoundRect(x + t / 2, y + h - t, w - t, t, r, c);            // d
    if (s & 0x20) spr.fillRoundRect(x, y + 1, t, hl, r, c);                          // f
    if (s & 0x02) spr.fillRoundRect(x + w - t, y + 1, t, hl, r, c);                  // b
    if (s & 0x10) spr.fillRoundRect(x, y + hh, t, hl, r, c);                         // e
    if (s & 0x04) spr.fillRoundRect(x + w - t, y + hh, t, hl, r, c);                 // c
}

// ---------------- 农历 / 二十四节气 ----------------
// 农历数据由 Python(lunardate) 生成并于生成时做了 4000 次往返校验，年范围 2020..2060
#define LUNAR_Y0 2020
#define LUNAR_YN 41
static const uint16_t LUNAR_CNY[LUNAR_YN] = {     // 正月初一对应公历 MMDD
    125, 212, 201, 122, 210, 129, 217, 206, 126, 213, 203, 123, 211, 131, 219, 208, 128, 215, 204, 124,
    212, 201, 122, 210, 130, 217, 206, 126, 214, 202, 123, 211, 201, 219, 208, 128, 215, 204, 124, 212,
    202,
};
static const uint16_t LUNAR_MASK[LUNAR_YN] = { // 13 位，第 i 位=1 表示该农历年第 i+1 个月 30 天
    5422, 1366, 2741, 5554, 1746, 3749, 1829, 1611, 3223, 3243, 1370, 2774, 2921, 5970, 2898, 2853, 6731, 2635, 1195, 1371,
    1453, 2922, 6994, 3474, 7461, 3365, 2645, 5293, 1206, 1461, 3498, 3785, 7826, 3730, 3366, 2646, 2647, 1366, 1749, 1877,
    1865,
};
static const uint8_t LUNAR_LEAP[LUNAR_YN] = { // 闰月号，0=无闰月
    4, 0, 0, 2, 0, 6, 0, 0, 5, 0, 0, 3, 0, 11, 0, 0, 6, 0, 0, 5,
    0, 0, 2, 0, 7, 0, 0, 5, 0, 0, 3, 0, 8, 0, 0, 6, 0, 0, 4, 0,
    0,
};

static const char *LUNAR_MNAME[12] = {"一", "二", "三", "四", "五", "六",
                                      "七", "八", "九", "十", "十一", "十二"};
static const char *LUNAR_DNAME[30] = {
    "初一", "初二", "初三", "初四", "初五", "初六", "初七", "初八", "初九", "初十",
    "十一", "十二", "十三", "十四", "十五", "十六", "十七", "十八", "十九", "二十",
    "廿一", "廿二", "廿三", "廿四", "廿五", "廿六", "廿七", "廿八", "廿九", "三十"
};

// 公历日期 → 连续天序号（避免依赖 timegm）
static long dnum(int y, int m, int d) {
    static const int cum[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    long yy = y;
    long days = (yy - 1) * 365 + (yy - 1) / 4 - (yy - 1) / 100 + (yy - 1) / 400;
    days += cum[m - 1] + d - 1;
    bool lp = (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
    if (lp && m > 2) days++;
    return days;
}

// 公历 → 农历文字，如「冬月初三」「闰六月初一」；超出表范围返回 "--"
static void lunarText(int sy, int sm, int sd, char *out, size_t n) {
    out[0] = 0;
    if (sy < LUNAR_Y0 || sy > LUNAR_Y0 + LUNAR_YN - 1) { snprintf(out, n, "--"); return; }
    int idx = sy - LUNAR_Y0;
    int ly = (sm * 100 + sd >= LUNAR_CNY[idx]) ? sy : sy - 1;   // 春节前算上一年
    if (ly < LUNAR_Y0) { snprintf(out, n, "--"); return; }
    int i = ly - LUNAR_Y0;
    long off = dnum(sy, sm, sd) - dnum(ly, LUNAR_CNY[i] / 100, LUNAR_CNY[i] % 100);
    int seqLen = LUNAR_LEAP[i] ? 13 : 12;
    int acc = 0, k = -1, day = 0;
    for (int j = 0; j < seqLen; j++) {
        int days = ((LUNAR_MASK[i] >> j) & 1) ? 30 : 29;
        if (off < acc + days) { k = j; day = (int)(off - acc) + 1; break; }
        acc += days;
    }
    if (k < 0 || day < 1 || day > 30) { snprintf(out, n, "--"); return; }
    // 顺序索引 → 月份号 + 是否闰月
    int mnum = 0; bool isLeap = false; int pos = 0;
    for (int m = 1; m <= 12; m++) {
        if (pos == k) { mnum = m; isLeap = false; break; }
        pos++;
        if (LUNAR_LEAP[i] == m) {
            if (pos == k) { mnum = m; isLeap = true; break; }
            pos++;
        }
    }
    if (mnum == 0) { snprintf(out, n, "--"); return; }
    snprintf(out, n, "%s%s月%s", isLeap ? "闰" : "", LUNAR_MNAME[mnum - 1], LUNAR_DNAME[day - 1]);
}

// 二十四节气：1900-01-06 02:05(UTC) 起的分钟偏移表，配合回归年长度推算
static const int TERM_OFF[24] = {
    0, 21208, 42467, 63836, 85337, 107014, 128867, 150921,
    173149, 195551, 218072, 240693, 263343, 285989, 308563, 331033,
    353350, 375494, 397447, 419210, 440795, 462224, 483532, 504758
};
static const char *TERM_NAME[24] = {
    "小寒", "大寒", "立春", "雨水", "惊蛰", "春分", "清明", "谷雨",
    "立夏", "小满", "芒种", "夏至", "小暑", "大暑", "立秋", "处暑",
    "白露", "秋分", "寒露", "霜降", "立冬", "小雪", "大雪", "冬至"
};

// 第 y 年第 k 个节气在北京时间的月、日
static void termDate(int y, int k, int *mo, int *dy) {
    double sec = 31556925.9747 * (y - 1900) + TERM_OFF[k] * 60.0;
    int64_t base = -2208462900LL;                 // 1900-01-06 02:05:00 UTC
    time_t t = (time_t)(base + (int64_t)(sec + 0.5) + 8 * 3600);
    struct tm tmv;
    gmtime_r(&t, &tmv);
    *mo = tmv.tm_mon + 1;
    *dy = tmv.tm_mday;
}

// 当前所处的节气（最近一个已到或当天的节气）
static void termText(int y, int mo, int dy, char *out, size_t n) {
    int today = mo * 100 + dy;
    int idx = -1;
    for (int k = 0; k < 24; k++) {
        int m2, d2;
        termDate(y, k, &m2, &d2);
        if (m2 * 100 + d2 <= today) idx = k;
    }
    if (idx < 0) idx = 23;                        // 1 月初还没到小寒 → 上一年冬至
    snprintf(out, n, "%s", TERM_NAME[idx]);
}


// 磁贴版时钟界面

static void renderClock(const struct tm &t, bool timeOk, uint32_t ms) {
    drawBackdrop(ms);
    char buf[40];

    // 顶栏磁贴
    tile(6, 6, 228, 34);
    cn("郴州", 14, 31, TFT_WHITE, F16);
    if (timeOk) {
        char lt[24], tt[12];
        lunarText(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, lt, sizeof(lt));
        termText(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, tt, sizeof(tt));
        int x = 56;                                       // 与"郴州"留出间距
        cn(lt, x, 31, TFT_WHITE, F16);
        u8f.setFont(F16);
        x += u8f.getUTF8Width(lt) + 8;                     // 农历与节气之间留 8px
        u8f.setFont(F16);
        cn(tt, x, 31, tft.color565(255, 190, 80), F16);   // 节气用暖金色区分
    } else {
        cn("农历同步中", 56, 31, C_TEXT_DIM, F16);
    }
    spr.fillCircle(222, 23, 4, wifiOk ? tft.color565(0, 230, 120) : TFT_RED);

    // 时间磁贴：自绘七段数码管，大号居中
    tile(6, 46, 228, 92);
    {
        const int dw = 30, dh = 64, th = 7, gap = 5, cw = 10, cgap = 6;
        const int totalW = dw * 4 + gap * 2 + cgap * 2 + cw;      // 152
        const int band = 170;                                     // HH:MM 区宽（右侧留给秒）
        int x0 = 10 + (band - totalW) / 2;
        int ty = 46 + (92 - dh) / 2;
        int dispH = timeOk ? t.tm_hour : 0;
        bool pm = (dispH >= 12);
        if (hour12) { dispH %= 12; if (dispH == 0) dispH = 12; }
        int h1 = timeOk ? dispH / 10 : -1, h2 = timeOk ? dispH % 10 : -1;
        if (timeOk && hour12 && dispH < 10) h1 = -1;      // 12 小时制不补前导 0
        int m1 = timeOk ? t.tm_min / 10 : -1,  m2 = timeOk ? t.tm_min % 10 : -1;
        int xs = x0 + (h1 < 0 ? (dw + gap) / 2 : 0);   // 前导位空出来时整块右移半格，保持视觉居中
        seg7(xs, ty, dw, dh, th, h1, TFT_WHITE); xs += dw + gap;
        seg7(xs, ty, dw, dh, th, h2, TFT_WHITE); xs += dw + cgap;
        int cx = xs + cw / 2;
        spr.fillCircle(cx, ty + dh / 2 - 11, 4, TFT_WHITE);
        spr.fillCircle(cx, ty + dh / 2 + 11, 4, TFT_WHITE);
        xs += cw + cgap;
        seg7(xs, ty, dw, dh, th, m1, TFT_WHITE); xs += dw + gap;
        seg7(xs, ty, dw, dh, th, m2, TFT_WHITE);
        if (timeOk && hour12) cnRight(pm ? "下午" : "上午", 231, 74, TFT_ORANGE, F12);
        // 秒：右侧常规粗体数字，橙色
        if (timeOk) {
            spr.setTextDatum(MR_DATUM);
            spr.setFreeFont(&FreeSansBold18pt7b);
            spr.setTextColor(TFT_ORANGE, C_PANEL);
            snprintf(buf, sizeof(buf), "%02d", t.tm_sec);
            spr.drawString(buf, 230, 92);
            spr.setTextDatum(TL_DATUM);
        } else {
            cnCenter("时间同步中…", 120, 104, C_TEXT_DIM, F12);
        }
    }

    // 太空人磁贴
    tile(6, 144, 111, 104);
    drawAstronautS(61, 176 + (int)(sinf(ms * 0.002f) * 4.0f), 0.6f, ms);

    // 天气磁贴
    tile(123, 144, 111, 104);
    drawWeatherIcon(146, 170, wx.code);
    spr.setTextDatum(TL_DATUM);
    spr.setFreeFont(&FreeSansBold18pt7b);
    spr.setTextColor(TFT_WHITE, C_PANEL);
    if (isfinite(wx.temp)) snprintf(buf, sizeof(buf), "%d", (int)lroundf(wx.temp));
    else                   strcpy(buf, "--");
    int tw = spr.textWidth(buf);
    spr.drawString(buf, 166, 148);
    spr.drawString("°", 166 + tw, 148);
    cnRight(wmoText(wx.code), 228, 190, TFT_CYAN, F16);
    // 高/低分成两段固定位置绘制，避免字挤在一起
    if (isfinite(wx.tmax)) {
        snprintf(buf, sizeof(buf), "高%d°", (int)lroundf(wx.tmax));
        cnBold(buf, 128, 214, TFT_RED, F16);
        snprintf(buf, sizeof(buf), "低%d°", (int)lroundf(wx.tmin));
        cnBold(buf, 182, 214, tft.color565(90, 170, 255), F16);
    } else {
        cn("天气加载中", 128, 214, TFT_WHITE, F12);
    }
    if (wx.rh >= 0) {
        cnBold("湿度", 128, 231, TFT_WHITE, F16);
        // 数字和百分号分开画，中间留 4px，不然 % 会贴死在数字上
        snprintf(buf, sizeof(buf), "%d", wx.rh);
        cnBold(buf, 176, 231, TFT_WHITE, F16);
        u8f.setFont(F16);
        int nw = u8f.getUTF8Width(buf);
        cnBold("%", 176 + nw + 4, 231, TFT_WHITE, F16);
    }
    if (wx.updated[0] && strcmp(wx.updated, "--:--"))
        snprintf(buf, sizeof(buf), "更新%s", wx.updated);
    else if (wx.valid)
        strcpy(buf, "更新刚刚");
    else
        strcpy(buf, "更新中…");
    cn(buf, 128, 246, C_TEXT_DIM, F12);

    // 日期磁贴：26px 大字，垂直居中在 30px 高的框内
    tile(6, 254, 228, 30);
    static const char *WD[] = {"日", "一", "二", "三", "四", "五", "六"};
    if (timeOk) snprintf(buf, sizeof(buf), "%d月%d日 周%s", t.tm_mon + 1, t.tm_mday, WD[t.tm_wday]);
    else        strcpy(buf, "日期同步中");
    cnCenterBold(buf, 120, 278, TFT_WHITE, F16);

    // 提示磁贴
    tile(6, 290, 228, 24);
    if (ms < toastUntilMs) cnCenter(toastText, 120, 307, TFT_YELLOW, F12);
    else cnCenter("短按BOOT对话  长按BOOT设置", 120, 307, C_TEXT_DIM, F12);

    spr.pushSprite(0, 0);
}

static void drawAstronaut(int cx, int cy, uint32_t ms) {
    spr.fillRoundRect(cx - 30, cy - 6, 60, 52, 14, C_SUIT_SHADE);
    capsule(cx - 12, cy + 44, cx - 22, cy + 66, 7, C_SUIT);
    capsule(cx + 12, cy + 44, cx + 20, cy + 64, 7, C_SUIT);
    spr.fillRoundRect(cx - 24, cy + 2, 48, 46, 14, C_SUIT);
    spr.fillRoundRect(cx - 12, cy + 12, 24, 16, 5, tft.color565(60, 70, 95));
    spr.fillCircle(cx - 5, cy + 20, 2, C_EYE);
    spr.fillCircle(cx + 5, cy + 20, 2, TFT_ORANGE);
    capsule(cx - 22, cy + 12, cx - 38, cy + 32, 7, C_SUIT);
    capsule(cx + 22, cy + 12, cx + 36, cy - 4, 7, C_SUIT);
    spr.fillCircle(cx - 38, cy + 32, 7, C_SUIT_SHADE);
    spr.fillCircle(cx + 36, cy - 4, 7, C_SUIT_SHADE);
    spr.fillCircle(cx, cy - 30, 35, C_SUIT);
    spr.drawCircle(cx, cy - 30, 35, C_SUIT_SHADE);
    spr.fillCircle(cx, cy - 30, 28, C_VISOR);
    spr.drawArc(cx, cy - 30, 24, 20, 120, 165, tft.color565(40, 60, 100), TFT_BLACK);

    bool happy = ms < happyUntilMs;
    bool blink = ms < blinkEndMs;
    float lookX = sinf(ms * 0.00037f) * 4.0f;
    float lookY = cosf(ms * 0.00029f) * 2.0f;
    for (int side = -1; side <= 1; side += 2) {
        int ex = cx + side * 11 + (int)lookX;
        int ey = cy - 32 + (int)lookY;
        if (happy) {
            spr.fillCircle(ex, ey + 3, 6, C_EYE);
            spr.fillCircle(ex, ey + 6, 6, C_VISOR);
        } else if (blink) {
            spr.fillRoundRect(ex - 6, ey, 12, 3, 1, C_EYE);
        } else {
            spr.fillRoundRect(ex - 6, ey - 9, 12, 18, 6, C_EYE_GLOW);
            spr.fillRoundRect(ex - 4, ey - 8, 8, 16, 4, C_EYE);
        }
    }
}

// ---------------- 音量条 ----------------
static void drawVolumeBar(int x, int y, int w, int h, uint16_t bg, uint16_t fg) {
    spr.fillRect(x, y, w, h, bg);
    spr.fillRect(x, y, w * volume / 100, h, fg);
    spr.drawRect(x, y, w, h, C_PANEL_LINE);
}

// ---------------- 旧版整屏时钟（未使用） ----------------
static void renderClockOld(const struct tm &t, bool timeOk, uint32_t ms) {
    drawBackdrop(ms);
    drawEarth(34, 262, 42);

    // 顶栏
    cn("郴州", 8, 18, TFT_WHITE, F16);
    spr.fillCircle(228, 13, 4, wifiOk ? tft.color565(0, 230, 120) : TFT_RED);

    // 大时间
    char buf[40];
    spr.setTextDatum(TC_DATUM);
    spr.setFreeFont(&FreeSansBold24pt7b);
    spr.setTextColor(TFT_WHITE, TFT_BLACK);
    if (timeOk) snprintf(buf, sizeof(buf), "%02d:%02d", t.tm_hour, t.tm_min);
    else        snprintf(buf, sizeof(buf), "--:--");
    spr.drawString(buf, 106, 56);

    if (timeOk) {
        spr.setFreeFont(&FreeSansBold12pt7b);
        spr.setTextColor(TFT_ORANGE, TFT_BLACK);
        snprintf(buf, sizeof(buf), "%02d", t.tm_sec);
        spr.setTextDatum(TL_DATUM);
        spr.drawString(buf, 196, 40);
    }

    // 日期
    static const char *WD[] = {"日", "一", "二", "三", "四", "五", "六"};
    if (timeOk) snprintf(buf, sizeof(buf), "%d月%d日 周%s", t.tm_mon + 1, t.tm_mday, WD[t.tm_wday]);
    else        snprintf(buf, sizeof(buf), "时间同步中…");
    cnCenter(buf, 120, 106, C_TEXT_DIM, F16);

    // 提示条 / 名称
    if (ms < toastUntilMs) {
        spr.fillRoundRect(40, 114, 160, 22, 8, C_PANEL);
        spr.drawRoundRect(40, 114, 160, 22, 8, C_PANEL_LINE);
        cnCenter(toastText, 120, 130, TFT_YELLOW, F12);
    } else {
        cnCenter("小智 · 太空时钟", 120, 130, TFT_CYAN, F12);
    }

    // 太空人
    int bob = (int)(sinf(ms * 0.002f) * 6.0f);
    drawAstronaut(120, 182 + bob, ms);

    // 天气面板
    spr.fillRoundRect(6, 250, 228, 64, 10, C_PANEL);
    spr.drawRoundRect(6, 250, 228, 64, 10, C_PANEL_LINE);
    drawWeatherIcon(40, 282, wx.code);

    spr.setTextDatum(TL_DATUM);
    spr.setFreeFont(&FreeSansBold24pt7b);
    spr.setTextColor(TFT_WHITE, C_PANEL);
    if (isfinite(wx.temp)) snprintf(buf, sizeof(buf), "%d", (int)lroundf(wx.temp));
    else                   snprintf(buf, sizeof(buf), "--");
    int tw = spr.textWidth(buf);
    spr.drawString(buf, 74, 254);
    spr.drawString("°", 74 + tw, 254);

    cnRight(wmoText(wx.code), 228, 276, TFT_CYAN, F16);

    if (isfinite(wx.tmax)) {
        snprintf(buf, sizeof(buf), "高%d° 低%d° 湿度%d%%",
                 (int)lroundf(wx.tmax), (int)lroundf(wx.tmin), wx.rh);
        cn(buf, 74, 294, TFT_LIGHTGREY, F12);
    } else {
        cn("天气加载中…", 74, 294, TFT_LIGHTGREY, F12);
    }
    snprintf(buf, sizeof(buf), "更新 %s", wx.updated);
    cn(buf, 74, 308, 0x528A, F12);

    spr.pushSprite(0, 0);
}

// ---------------- 设置菜单 ----------------
static void renderMenu(uint32_t ms) {
    char buf[8];
    drawBackdrop(ms);
    spr.fillRoundRect(12, 58, 216, 212, 12, C_PANEL);
    spr.drawRoundRect(12, 58, 216, 212, 12, C_PANEL_LINE);
    cnCenter("设置", 120, 86, TFT_WHITE, F16);

    // 四行：行距 36、行高 32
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
    cnCenter("短按BOOT切换  长按BOOT保存返回", 120, 264, TFT_CYAN, F12);
    spr.pushSprite(0, 0);
}

// ---------------- 小智对话界面 ----------------
static I2SClass i2sMic(I2S_NUM_0);
static bool     micOn = false;
static int32_t  micBuf[1920];      // 60ms：16kHz 立体声 32bit
static uint8_t  wave[100];         // 波形历史（每点 0..13）
static int      micPeak = 0;
static volatile int micLevel = 0;   // 0..100 对数电平（快上冲、慢回落）
static volatile int micHold  = 0;   // 峰值保持线
static volatile int micSkip  = 8;   // 开麦前几帧是直流冲击，先丢掉电平
static volatile uint32_t upFrames = 0;   // 已成功发出的上行语音帧数（诊断用）
static volatile uint32_t upBytes  = 0;   // 上行字节数（算平均包长，判断发的是语音还是静音）
static const char *talkStatus = "正在连接小智…";

static void micBegin() {
    if (micOn) return;
#ifdef TEST_NO_MIC
    Serial.printf("[dbg] mic skipped wave=%p spr=%p\n", (void *)wave, (void *)&spr);
    micOn = true;   // 假装开启，让合成波形仍能绘制
    return;
#endif
    i2sMic.setPins(MIC_SCK, MIC_WS, -1, MIC_DIN, -1);
    micOn = i2sMic.begin(I2S_MODE_STD, 16000, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    Serial.printf("[mic] begin=%d stackfree=%u\n", micOn, (unsigned)uxTaskGetStackHighWaterMark(NULL));
    memset(wave, 0, sizeof(wave));
}

static void micEnd() {
    if (!micOn) return;
    i2sMic.end();
    micOn = false;
}

// ---------------- 云端状态（前向声明，供音频链路使用） ----------------
static bool xzUp = false, xzHelloed = false;
static void xzSendFrame(uint8_t op, const uint8_t *data, size_t len);

// ---------------- 音频编解码（opus ↔ I2S） ----------------
static I2SClass     i2sSpk(I2S_NUM_1);
static bool         spkOn = false;
static OpusEncoder *opEnc = nullptr;
static OpusDecoder *opDec = nullptr;
static int16_t      pcmIn[960];
static int16_t      pcmOut[1920];
static uint8_t      opusBuf[400];
static bool         ttsPlaying = false;
static int          uplinkMode = 1;    // 0=关 1=编码+发送 2=假数据发送（调试用，串口 u 切换）
static uint8_t      silFrame[200];     // 预编码的静音帧（播放期间维持上行，避免云端超时断线）
static int          silLen = 0;
static uint32_t     micMuteUntil = 0;  // 防回声：这段时间内上行一律发静音帧

// opus 编码栈需求大，单独放大栈任务跑，避免压垮 loop 任务栈
struct AudFrame { uint16_t len; uint8_t data[200]; };
static QueueHandle_t audQ = nullptr;
static TaskHandle_t  audTaskH = nullptr;
static volatile bool audRun = false;
static void audTaskBody(void *);

// 播放侧：解码同样吃栈，独立任务跑
static int16_t pcmSt[3840];
struct PlayFrame { uint16_t len; uint8_t data[256]; };
static QueueHandle_t playQ = nullptr;
static TaskHandle_t  playTaskH = nullptr;
static volatile bool playRun = false;
static volatile bool playPrebuf = false;     // 首帧前先攒几帧，避免开头卡顿
static volatile uint32_t playStartMs = 0;
static void playTaskBody(void *);

static void audioBegin() {
    // 注意：opus 编码/解码创建都要吃大栈，绝不能放在 loop 任务里做（会冲掉堆，
    // 表现就是按 BOOT 进对话直接 Guru Meditation / 花屏）。全部下沉到两个大栈任务。
    if (!spkOn) {
        i2sSpk.setPins(SPK_BCLK, SPK_LRCK, SPK_DOUT, -1, -1);
        spkOn = i2sSpk.begin(I2S_MODE_STD, 24000, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    }
    if (!audTaskH) {
        if (!audQ) audQ = xQueueCreate(8, sizeof(AudFrame));
        audRun = true;
        if (xTaskCreatePinnedToCore(audTaskBody, "audEnc", 32768, nullptr, 3, &audTaskH, 1) != pdPASS) {
            Serial.println("[aud] task create failed"); audTaskH = nullptr; audRun = false;
        }
    }
    if (!playTaskH) {
        if (!playQ) playQ = xQueueCreate(64, sizeof(PlayFrame));
        playRun = true;
        if (xTaskCreatePinnedToCore(playTaskBody, "audPlay", 32768, nullptr, 4, &playTaskH, 1) != pdPASS) {
            Serial.println("[aud] play task create failed"); playTaskH = nullptr; playRun = false;
        }
    }
    Serial.printf("[aud] spk=%d port=%d/%d heap=%u\n", spkOn, (int)i2sMic.getPort(), (int)i2sSpk.getPort(),
                  ESP.getFreeHeap());
}

static void audioEnd() {
    ttsPlaying = false;
    if (playTaskH) {
        playRun = false;
        for (int i = 0; i < 50 && playTaskH; i++) delay(10);
        if (playTaskH) { vTaskDelete(playTaskH); playTaskH = nullptr; }
    }
    if (audTaskH) {
        audRun = false;
        for (int i = 0; i < 50 && audTaskH; i++) delay(10);
        if (audTaskH) { vTaskDelete(audTaskH); audTaskH = nullptr; }
    }
    if (spkOn) { i2sSpk.end(); spkOn = false; }
}

// ---------------- 板载 RGB 灯：跟着说话节奏闪 ----------------
// 小智说话 → 蓝色（亮度跟播放电平），我说话 → 粉色（亮度跟麦克风电平）
#define LED_PIN 48
static volatile int spkLevel = 0;          // 播放侧电平 0..100，由 playOpus 写入
static int          ledR = -1, ledG = -1, ledB = -1;

static void ledShow(int r, int g, int b) {
    if (r == ledR && g == ledG && b == ledB) return;   // 同一颜色不重复驱动，省 RMT 时间
    ledR = r; ledG = g; ledB = b;
    rgbLedWrite(LED_PIN, (uint8_t)r, (uint8_t)g, (uint8_t)b);
}

static void ledUpdate(uint32_t ms) {
    static uint32_t lastMs = 0;
    if (ms - lastMs < 20) return;
    lastMs = ms;

    if (!ledFx) {                                   // 灯效关闭：熄灯并且不再计算
        spkLevel = 0;
        ledShow(0, 0, 0);
        return;
    }

    int spk = spkLevel;
    if (spk > 0) spkLevel = spk - (spk / 3 + 1);       // 帧间自然衰减，形成一跳一跳的节奏

    int r = 0, g = 0, b = 0;
    static bool pinkOn = false;
    if (spk > 4 || ttsPlaying) {
        int k = (spk < 4) ? 18 : 30 + spk * 3 / 2;     // 正在说话时给一点底色，停顿处变暗
        if (k > 255) k = 255;
        g = k * 28 / 100;                              // 蓝色 (0, 0.28k, k)
        b = k;
        pinkOn = false;
    } else {
        // 粉色起亮门槛抬到 58 且原始峰值 > 2000（底噪实测 0~26），只对着麦克风正常说话才亮；
        // 回落到 40 才熄，留滞回不带闪
        if (micLevel > 58 && micPeak > 2000) pinkOn = true;
        else if (micLevel < 40) pinkOn = false;
        if (pinkOn) {
            int k = (micLevel - 40) * 24 / 6;          // 超过门槛后按音量线性加亮
            if (k > 255) k = 255;
            if (k < 0) k = 0;
            r = k;
            g = k * 18 / 100;
            b = k * 60 / 100;
        }
    }
    ledShow(r, g, b);
}

// 播放一段 opus（24k 单声道 → 双声道复制，避免功放声道选择导致无声）
static void playOpus(const uint8_t *data, size_t len) {
    static int played = 0;
    // 卡顿探针：正常每 60ms 一帧，间隔明显变大就是队列被抽空了
    static uint32_t lastPlayMs = 0;
    uint32_t nowMs = millis();
    if (lastPlayMs && nowMs - lastPlayMs > 100 && nowMs - lastPlayMs < 900)
        Serial.printf("[aud] gap=%ums\n", nowMs - lastPlayMs);
    lastPlayMs = nowMs;
    if (!opDec || !spkOn) return;
    int n = opus_decode(opDec, data, (opus_int32)len, pcmOut, 1920, 0);
    if (n <= 0) { Serial.printf("[aud] dec fail n=%d\n", n); return; }
    played++;
    if (played % 20 == 1) Serial.printf("[aud] play#%d n=%d len=%u peak=%d heap=%u\n", played, n, (unsigned)len,
                                        micPeak, ESP.getFreeHeap());
    // 音量为 0 时真静音：写全零帧占住 I2S 时钟（直接不写会让功放欠采样出杂音）
    if (volume == 0) {
        memset(pcmSt, 0, (size_t)n * 4);
        spkLevel = 0;
        i2sSpk.write((uint8_t *)pcmSt, (size_t)n * 4);
        return;
    }
    // 增益 0.2x ~ 2.2x，volume 为 1..100 百分比（0 已在上面静音返回）
    int g = 2 + ((int)volume * 20 + 50) / 100;
    for (int i = 0; i < n; i++) {
        int32_t v = (int32_t)pcmOut[i] * g / 10;
        if (v > 32767) v = 32767;
        else if (v < -32768) v = -32768;
        pcmSt[2 * i] = (int16_t)v;
        pcmSt[2 * i + 1] = (int16_t)v;
    }
    // 板载灯用：这一帧的峰值 → 0..100 的对数电平（和麦克风电平同一套标度）
    int pk = 0;
    for (int i = 0; i < n; i++) {
        int a = pcmOut[i];
        if (a < 0) a = -a;
        if (a > pk) pk = a;
    }
    if (pk > 60) {
        float db = 20.0f * log10f((float)pk / 32768.0f);
        int t = (int)((db + 48.0f) * 100.0f / 42.0f);
        if (t < 0) t = 0;
        if (t > 100) t = 100;
        if (t > spkLevel) spkLevel = t;      // 上冲立刻跟上，回落交给 ledUpdate
    }
    i2sSpk.write((uint8_t *)pcmSt, (size_t)n * 4);
}

// 本地试音：1kHz 正弦 1 秒（串口 p 触发，用于验证功放/喇叭）
static void playTestTone() {
    if (!spkOn) return;
    const int fs = 24000, total = fs;
    for (int done = 0; done < total; done += 960) {
        int chunk = total - done < 960 ? total - done : 960;
        for (int i = 0; i < chunk; i++) {
            int16_t v = (int16_t)(sinf(2.0f * 3.14159265f * 1000.0f * (done + i) / fs) * 12000 * volume / 100);
            pcmSt[2 * i] = v;
            pcmSt[2 * i + 1] = v;
        }
        i2sSpk.write((uint8_t *)pcmSt, (size_t)chunk * 4);
    }
    Serial.println("[aud] test tone done");
}

// 播放任务：解码 + 输出（opus 解码同样吃栈，不能放在 loop 任务里）
static void playTaskBody(void *) {
    if (!opDec) {
        int err = 0;
        opDec = opus_decoder_create(24000, 1, &err);
        if (err != OPUS_OK || !opDec) { Serial.printf("[aud] dec err=%d\n", err); opDec = nullptr; }
        else Serial.printf("[aud] dec ok heap=%u\n", ESP.getFreeHeap());
    }
    while (playRun) {
        // 开盘预缓冲：等队列里有 3 帧（约 180ms）再开始播，吃掉网络抖动
        if (playPrebuf) {
            if (uxQueueMessagesWaiting(playQ) >= 3 || (uint32_t)(millis() - playStartMs) > 400) {
                playPrebuf = false;
            } else {
                vTaskDelay(pdMS_TO_TICKS(5));
                continue;
            }
        }
        PlayFrame f;
        if (xQueueReceive(playQ, &f, pdMS_TO_TICKS(50)) == pdTRUE) {
            if (mode != MODE_TALK && !xzReqEnter) continue;     // 时钟页不出声（只作唤醒监听）
            playOpus(f.data, f.len);
        }
    }
    playTaskH = nullptr;
    vTaskDelete(nullptr);
}

static void xzSendTxt(const char *js);   // 定义在后面，这里先声明

// 采集：先把 I2S 读到的碎片样本攒够 960 个（正好 60ms@16k）再编码。
// 之前是「读到多少就编多少」，帧长忽长忽短，云端按 60ms 解码后语速被拉歪，
// 识别出来全是乱码，这些乱码还会累积成对话历史。
static const int MIC_GATE = 260;   // 底噪门限（peak，约 -42dBFS），低于它按静音发
static volatile uint32_t micSamples = 0;   // 累计采集样本数（算真实采样率）
static int16_t micAcc[1920];
static int     micAccN = 0;

// ---------------- 离线唤醒：esp-sr WakeNet9（你好小智） ----------------
// 模型取自本机原厂固件的 model 分区（wn9_nihaoxiaozhi_tts / wakenet9l），
// 烧到 flash 的 model 分区后由 esp-sr 直接 mmap，识别全程不联网、不耗额度。
static srmodel_list_t       *wnModels = nullptr;
static const esp_wn_iface_t *wnIface  = nullptr;
static model_iface_data_t   *wnData   = nullptr;
static bool     wnReady = false;
static uint32_t wakeRebuildMs = 0;
static int      wnChunk = 0;
static uint32_t wnHits = 0, lastWakeMs = 0, wnScans = 0;
static uint32_t wakeMuteUntil = 0;        // 开麦瞬间的直流冲击别当真
static float    wnTh = 0.42f;              // 当前判定阈值（串口 j/k 可调）
static int16_t  wnBuf[1024];
static int      wnBufN = 0;

static bool wakeBegin() {
    wnModels = esp_srmodel_init("model");
    if (!wnModels || wnModels->num <= 0) { Serial.println("[wn] model partition missing"); return false; }
    Serial.printf("[wn] models=%d\n", wnModels->num);
    for (int i = 0; i < wnModels->num; i++) {
        char *nm = wnModels->model_name[i];
        char *wd = nm ? esp_srmodel_get_wake_words(wnModels, nm) : nullptr;
        Serial.printf("[wn]  - %s (%s)\n", nm ? nm : "?", wd ? wd : "");
    }
    char *name = esp_srmodel_filter(wnModels, ESP_WN_PREFIX, "nihaoxiaozhi");
    if (!name) name = esp_srmodel_filter(wnModels, ESP_WN_PREFIX, nullptr);
    if (!name) { Serial.println("[wn] no wakenet in pack"); return false; }
    wnIface = esp_wn_handle_from_name(name);
    if (!wnIface) { Serial.printf("[wn] iface null for %s\n", name); return false; }
    wnData = wnIface->create(name, DET_MODE_90);
    if (!wnData) wnData = wnIface->create(name, DET_MODE_95);
    if (!wnData) { Serial.printf("[wn] create failed %s heap=%u\n", name, ESP.getFreeHeap()); return false; }
    wnChunk = wnIface->get_samp_chunksize(wnData);
    int rate = wnIface->get_samp_rate(wnData);
    if (wnChunk <= 0 || wnChunk > (int)(sizeof(wnBuf) / sizeof(wnBuf[0]))) {
        Serial.printf("[wn] bad chunk=%d\n", wnChunk);
        return false;
    }
    int words = wnIface->get_word_num(wnData);
    char *w1 = words > 0 ? wnIface->get_word_name(wnData, 1) : nullptr;
    float th0 = wnIface->get_det_threshold(wnData, 1);
    wnIface->set_det_threshold(wnData, wnTh, 1);   // 默认 0.63 对远场音太严，默认降到 0.42
    float th1 = wnIface->get_det_threshold(wnData, 1);
    wnReady = true;
    wakeMuteUntil = millis() + 1200;
    Serial.printf("[wn] ready model=%s chunk=%d rate=%d words=%d(%s) th=%.3f->%.3f heap=%u\n",
                  name, wnChunk, rate, words, w1 ? w1 : "", th0, th1, ESP.getFreeHeap());
    return true;
}

static void wakeReset() {
    wnBufN = 0;
    if (wnReady && wnIface && wnData) wnIface->clean(wnData);
}

// 进对话前先释放模型（约 23KB），否则 TLS 握手分配不出内存；退出后再重建
static void wakeStop() {
    wnBufN = 0;
    if (wnData && wnIface) wnIface->destroy(wnData);
    wnData = nullptr;
    wnReady = false;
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
    Serial.printf("[wn] WAKE hit=%u peak=%d heap=%u\n", (unsigned)wnHits, micPeak, ESP.getFreeHeap());
}

static inline void wakeFeed(int16_t v) {
    if (!wnReady) return;
    if (mode != MODE_CLOCK || ttsPlaying || (int32_t)(millis() - wakeMuteUntil) < 0) { wnBufN = 0; return; }
    wnBuf[wnBufN++] = v;
    if (wnBufN >= wnChunk) {
        wnBufN = 0;
        wnScans++;
        if (wnIface->detect(wnData, wnBuf) > 0) wakeHit();
    }
}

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
        micSamples++;
        if (micAccN < 1920) micAcc[micAccN++] = (int16_t)s;
        wakeFeed((int16_t)s);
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

    // 时钟页一个字节都不传：唤醒完全由本地 WakeNet 判定，只有进了对话页才上传声音
    if (mode != MODE_TALK) return;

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

// 编码任务：只做「读麦 + 编码 + 入队」，发送留给 loop 任务
// opus 编码器创建与静音帧预编码都在这里做（本任务 32KB 栈），不能在 loop 里做
static void audTaskBody(void *) {
    if (!opEnc) {
        int err = 0;
        opEnc = opus_encoder_create(16000, 1, OPUS_APPLICATION_VOIP, &err);
        if (err != OPUS_OK || !opEnc) { Serial.printf("[aud] enc err=%d\n", err); opEnc = nullptr; }
        else {
            opus_encoder_ctl(opEnc, OPUS_SET_BITRATE(16000));
            opus_encoder_ctl(opEnc, OPUS_SET_COMPLEXITY(2));
            opus_encoder_ctl(opEnc, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
            Serial.printf("[aud] enc ok heap=%u\n", ESP.getFreeHeap());
        }
    }
    if (opEnc && silLen == 0) {
        static int16_t z[960];
        memset(z, 0, sizeof(z));
        int n = opus_encode(opEnc, z, 960, silFrame, sizeof(silFrame) - 8);
        if (n > 0) silLen = n;
        Serial.printf("[aud] silence=%d heap=%u\n", silLen, ESP.getFreeHeap());
    }
    while (audRun) {
        micPoll();
        vTaskDelay(1);
    }
    audTaskH = nullptr;
    vTaskDelete(nullptr);
}

// 对话气泡（微信风格）：who=0 小智左侧 / who=1 我在右侧
#define TALK_MSGS 6
#define TALK_MAXLINES 3
#define TALK_BUBBLE_TEXTW 168
#define TALK_LINE_H 19

struct TalkMsg {
    uint8_t who;
    uint8_t nLines;
    char lines[TALK_MAXLINES][40];
};
static TalkMsg talkMsgs[TALK_MSGS];
static uint8_t talkMsgCnt = 0;
static volatile bool talkDirty = true;   // 只有内容变了才重绘，避免整屏 SPI 抖动干扰音频
static portMUX_TYPE talkMux = portMUX_INITIALIZER_UNLOCKED;   // 气泡队列：语音任务写、loop 读

// 唤醒 / 退出：任务侧只置请求，真正的界面切换在 loop 里做（mode 只由 loop 改）
// 关键词匹配：UTF-8 子串即可
static bool kwHit(const char *s, const char *kw) {
    return s && kw && *kw && strstr(s, kw) != nullptr;
}
static bool isWakeWord(const char *s) {
    return kwHit(s, "小智") || kwHit(s, "小志");     // ASR 常把“智”听成“志”
}
static bool isStopCmd(const char *s) {
    static const char *w[] = {
        "停止", "停下", "别说了", "不要说了", "不用说了", "不用了",
        "退出", "结束对话", "关闭对话", "不聊了", "先这样", "退下",
        "再见", "拜拜", "睡觉", "静音", "闭嘴"
    };
    for (auto p : w) if (strstr(s, p)) return true;
    return false;
}

static void talkClear() {
    portENTER_CRITICAL(&talkMux);
    talkMsgCnt = 0;
    memset(talkMsgs, 0, sizeof(talkMsgs));
    portEXIT_CRITICAL(&talkMux);
    talkDirty = true;
}

static void pushTalkLine(const char *s, uint8_t who) {
    portENTER_CRITICAL(&talkMux);
    if (talkMsgCnt == 0 || talkMsgs[talkMsgCnt - 1].who != who ||
        talkMsgs[talkMsgCnt - 1].nLines >= TALK_MAXLINES) {
        if (talkMsgCnt >= TALK_MSGS) {
            for (int i = 0; i < TALK_MSGS - 1; i++) talkMsgs[i] = talkMsgs[i + 1];
            talkMsgCnt = TALK_MSGS - 1;
        }
        memset(&talkMsgs[talkMsgCnt], 0, sizeof(TalkMsg));
        talkMsgs[talkMsgCnt].who = who;
        talkMsgCnt++;
    }
    TalkMsg &m = talkMsgs[talkMsgCnt - 1];
    strncpy(m.lines[m.nLines], s, 39);
    m.lines[m.nLines][39] = 0;
    m.nLines++;
    talkDirty = true;
    portEXIT_CRITICAL(&talkMux);
}

static int utf8SeqLen(unsigned char c) {
    if (c < 0x80) return 1;
    if ((c >> 5) == 0x6) return 2;
    if ((c >> 4) == 0xE) return 3;
    if ((c >> 3) == 0x1E) return 4;
    return 1;
}

// 按气泡宽度折行推入（who: 0=小智 1=我）
static void pushTalkText(const char *s, uint8_t who = 0) {
    if (!s || !*s) return;
    // 去重：同一方连续两次推同样的文字（云端会同时发 sentence_start 和 sentence_end 带 text）只留一条
    static char lastTxt[2][96];
    char cur[96];
    strncpy(cur, s, 95); cur[95] = 0;
    if (!strcmp(lastTxt[who], cur)) return;
    strcpy(lastTxt[who], cur);
    Serial.printf("[talk] add w%d %u bytes\n", who, (unsigned)strlen(s));
    u8f.setFont(F16);
    char buf[40];
    int n = 0;
    const char *p = s;
    while (*p) {
        int l = utf8SeqLen((unsigned char)*p);
        if (n + l >= 39) { buf[n] = 0; pushTalkLine(buf, who); n = 0; }
        memcpy(buf + n, p, l);
        n += l;
        buf[n] = 0;
        if (u8f.getUTF8Width(buf) > TALK_BUBBLE_TEXTW) {
            buf[n - l] = 0;
            if (n - l > 0) pushTalkLine(buf, who);
            memcpy(buf, p, l);
            n = l;
            buf[n] = 0;
        }
        p += l;
    }
    if (n > 0) { buf[n] = 0; pushTalkLine(buf, who); }
}

// 波形面板（保留备用：麦克风电平平移）
__attribute__((noinline))
static void drawWavePanel(int top) {
    spr.fillRoundRect(14, top, 212, 70, 8, C_PANEL);
    spr.drawRoundRect(14, top, 212, 70, 8, C_PANEL_LINE);
    uint16_t c = tft.color565(0, 230, 200);
    for (int i = 0; i < 100; i++) {
        uint8_t h = wave[i];
        if (h == 0) continue;
        if (h > 13) h = 13;
        spr.fillRect(22 + i * 2, 244 - h, 2, h * 2, c);
    }
}

// 聊天气泡区：整块上半屏都是对话文字
static const uint16_t C_BUBBLE_ME   = 0x064C;  // 微信绿 (0,206,96)
static const uint16_t C_BUBBLE_HER  = 0x3254;  // 蓝灰 (58,74,166)

__attribute__((noinline))
static void drawTalkArea() {
    const int areaTop = 38, areaBottom = 262;
    // 语音任务会同时往里写，先拍快照再画，避免读到写一半的结构（nLines 越界会画飞）
    static TalkMsg snap[TALK_MSGS];
    uint8_t cnt;
    portENTER_CRITICAL(&talkMux);
    memcpy(snap, talkMsgs, sizeof(snap));
    cnt = talkMsgCnt;
    portEXIT_CRITICAL(&talkMux);
    if (cnt > TALK_MSGS) cnt = TALK_MSGS;
    for (int i = 0; i < cnt; i++) if (snap[i].nLines > TALK_MAXLINES) snap[i].nLines = TALK_MAXLINES;

    if (cnt == 0) {
        cnCenter("按住说句话试试～", 120, 150, C_TEXT_DIM, F16);
        return;
    }
    int yCursor = areaBottom;
    int first = cnt;
    for (int i = cnt - 1; i >= 0; i--) {
        int h = snap[i].nLines * TALK_LINE_H + 10;
        if (yCursor - h < areaTop) break;
        yCursor -= h;
        first = i;
        if (i > 0) yCursor -= 6;
    }
    int yy = yCursor;
    for (int i = first; i < cnt; i++) {
        TalkMsg &m = snap[i];
        int h = m.nLines * TALK_LINE_H + 10;
        int tw = 0;
        u8f.setFont(F16);
        for (int k = 0; k < m.nLines; k++) {
            int w = u8f.getUTF8Width(m.lines[k]);
            if (w > tw) tw = w;
        }
        int bw = tw + 14;
        bool me = (m.who != 0);
        int bx = me ? (232 - bw) : 8;
        spr.fillRoundRect(bx, yy, bw, h, 7, me ? C_BUBBLE_ME : C_BUBBLE_HER);
        for (int k = 0; k < m.nLines; k++) {
            cn(m.lines[k], bx + 7, yy + 19 + k * TALK_LINE_H, TFT_WHITE, F16);
        }
        yy += h + 6;
    }
}

// 麦克风电平条：直接画到屏幕（不进 sprite），这样可以高频刷新而不整屏推送
static void drawMicBar() {
    const int x = 10, y = 264, w = 220, h = 8;
    int lv = micLevel;
    tft.fillRect(x, y, w, h, C_PANEL_LINE);
    int fw = w * lv / 100;
    if (fw > 1) {
        uint16_t c = lv > 85 ? tft.color565(255, 180, 0)
                   : (lv > 55 ? tft.color565(120, 230, 60) : tft.color565(0, 220, 200));
        tft.fillRect(x, y, fw, h, c);
    }
    int pw = w * micHold / 100;               // 峰值保持白线
    if (pw >= 2) tft.fillRect(x + pw - 2, y, 2, h, TFT_WHITE);
}

static void renderTalk(uint32_t ms) {
    drawBackdrop(ms);
    cn("小智对话", 14, 26, TFT_WHITE, F16);
    cnRight(talkStatus, 228, 26, TFT_CYAN, F12);

    drawTalkArea();

    // 底部麦克风电平条在 pushSprite 之后直绘（见下），这里只占位
    // 音量
    cn("音量", 16, 292, TFT_LIGHTGREY, F12);
    drawVolumeBar(56, 282, 120, 12, 0x0004, TFT_GREEN);
    char b[8];
    if (volume == 0) snprintf(b, sizeof(b), "静音");
    else             snprintf(b, sizeof(b), "%d%%", volume);
    cn(b, 184, 292, volume == 0 ? TFT_ORANGE : TFT_WHITE, F12);

    cnCenter("左右键音量(可长按)  短按BOOT退出", 120, 312, 0x528A, F12);
    spr.pushSprite(0, 0);
    drawMicBar();
}

// ---------------- 小智云端对话（自研最简 WebSocket 客户端） ----------------
static WiFiClientSecure xzs;
static uint32_t xzLastTry = 0;
static char     xzSession[48] = "";
static char     xzActCode[16] = "";
static char     xzDevId[24] = "";
static char     xzCliId[16] = "";
static uint8_t  rxBuf[6144];
static size_t   rxLen = 0;
static volatile bool xzNeedAbort = false;   // 时钟页不想出声：收到云端播报就打断
static uint32_t xzAbortMs = 0;

static const char *XZ_HELLO =
    "{\"type\":\"hello\",\"version\":1,\"transport\":\"websocket\","
    "\"features\":{\"mcp\":true},\"audio_params\":{\"format\":\"opus\","
    "\"sample_rate\":16000,\"channels\":1,\"frame_duration\":60}}";

static void xzSendFrame(uint8_t op, const uint8_t *data, size_t len) {
    if (!xzUp) return;
    uint8_t h[10];
    size_t hl;
    h[0] = 0x80 | op;
    if (len < 126) { h[1] = 0x80 | (uint8_t)len; hl = 2; }
    else if (len < 65536) { h[1] = 0x80 | 126; h[2] = len >> 8; h[3] = len & 0xFF; hl = 4; }
    else { h[1] = 0x80 | 127; for (int i = 0; i < 8; i++) h[2 + i] = (len >> (56 - 8 * i)) & 0xFF; hl = 10; }
    uint8_t mask[4];
    for (int i = 0; i < 4; i++) mask[i] = (uint8_t)(esp_random() & 0xFF);
    xzs.write(h, hl);
    xzs.write(mask, 4);
    uint8_t tmp[256];
    size_t off = 0;
    while (off < len) {
        size_t n = len - off;
        if (n > sizeof(tmp)) n = sizeof(tmp);
        for (size_t i = 0; i < n; i++) tmp[i] = data[off + i] ^ mask[(off + i) & 3];
        xzs.write(tmp, n);
        off += n;
    }
}

static void xzSendTxt(const char *s) { xzSendFrame(0x1, (const uint8_t *)s, strlen(s)); }

// ---------------- MCP 工具：让小智语音调节亮度 / 音量 ----------------
static void applyBrightness();   // 定义在后面

static void mcpToolResult(int id, const char *text) {
    String s = "{\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":";
    s += id;
    s += ",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"";
    s += text;
    s += "\"}],\"isError\":false}}}";
    xzSendTxt(s.c_str());
}

static void mcpToolError(int id, const char *text) {
    String s = "{\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":";
    s += id;
    s += ",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"";
    s += text;
    s += "\"}],\"isError\":true}}}";
    xzSendTxt(s.c_str());
}

static void mcpToolList(int id) {
    String s = "{\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":";
    s += id;
    s += ",\"result\":{\"tools\":["
         "{\"name\":\"self.get_device_status\","
         "\"description\":\"查询设备当前状态，包括屏幕亮度、音量和说话灯效开关（亮度/音量为 0-100 百分比）\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{}}},"
         "{\"name\":\"self.screen.set_brightness\","
         "\"description\":\"设置屏幕亮度，brightness 为 0-100 的整数，0 最暗、100 最亮\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"brightness\":{\"type\":\"integer\","
         "\"description\":\"亮度百分比 0-100\"}},\"required\":[\"brightness\"]}},"
         "{\"name\":\"self.audio_speaker.set_volume\","
         "\"description\":\"设置扬声器音量，volume 为 0-100 的整数，0 静音、100 最大\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"volume\":{\"type\":\"integer\","
         "\"description\":\"音量百分比 0-100\"}},\"required\":[\"volume\"]}},"
         "{\"name\":\"self.led.set_effect\","
         "\"description\":\"开关板载灯效：灯效开启时设备说话会闪蓝光、用户说话会闪粉光。"
         "用户说打开/关闭灯效、关掉闪灯时用这个工具，enabled 传 true 开启、false 关闭\","
         "\"inputSchema\":{\"type\":\"object\",\"properties\":{\"enabled\":{\"type\":\"boolean\","
         "\"description\":\"true 打开灯效，false 关闭灯效\"}},\"required\":[\"enabled\"]}}"
         "]}}}";
    xzSendTxt(s.c_str());
}

static void saveCfgQuick() {
    prefs.begin("clock", false);
    prefs.putUChar("blp", bright);
    prefs.putUChar("volp", volume);
    prefs.putUChar("ledp", ledFx);
    prefs.end();
}

static void mcpToolCall(int id, const char *name, JsonVariant args) {
    char b[96];
    if (!strcmp(name, "self.audio_speaker.set_volume")) {
        int v = args["volume"] | -1;
        if (v < 0) v = 0;
        if (v > 100) v = 100;
        volume = (uint8_t)v;
        saveCfgQuick();
        Serial.printf("[mcp] set volume=%d\n", volume);
        snprintf(b, sizeof(b), volume == 0 ? "已静音" : "音量已调到 %d%%", volume);
        mcpToolResult(id, b);
        if (mode == MODE_CLOCK) {
            if (volume == 0) { snprintf(toastText, sizeof(toastText), "已静音"); toastUntilMs = millis() + 1600; }
            else showToast("音量 %d", volume);
        }
    } else if (!strcmp(name, "self.screen.set_brightness")) {
        int v = args["brightness"] | -1;
        if (v < 0) v = 0;
        if (v < 1) v = 1;
        if (v > 100) v = 100;
        bright = (uint8_t)v;
        applyBrightness();
        saveCfgQuick();
        Serial.printf("[mcp] set brightness=%d\n", bright);
        snprintf(b, sizeof(b), "屏幕亮度已调到 %d%%", bright);
        mcpToolResult(id, b);
        if (mode == MODE_CLOCK) showToast("亮度 %d", bright);
    } else if (!strcmp(name, "self.led.set_effect")) {
        bool on = true;
        if (args["enabled"].is<bool>()) on = args["enabled"].as<bool>();
        else if (args["enabled"].is<const char *>()) {
            const char *t = args["enabled"];
            on = !(t && (!strcmp(t, "false") || !strcmp(t, "off") || !strcmp(t, "0")));
        }
        ledFx = on ? 1 : 0;
        if (!ledFx) { spkLevel = 0; ledShow(0, 0, 0); }
        saveCfgQuick();
        Serial.printf("[mcp] ledFx=%d\n", (int)ledFx);
        snprintf(b, sizeof(b), ledFx ? "说话灯效已打开" : "说话灯效已关闭");
        mcpToolResult(id, b);
        if (mode == MODE_CLOCK) {
            snprintf(toastText, sizeof(toastText), "%s", ledFx ? "灯效 开" : "灯效 关");
            toastUntilMs = millis() + 1600;
        }
    } else if (!strcmp(name, "self.get_device_status")) {
        snprintf(b, sizeof(b), "亮度 %d%%，音量 %d%%，灯效%s，%d小时制", bright, volume, ledFx ? "开" : "关", hour12 ? 12 : 24);
        mcpToolResult(id, b);
        Serial.printf("[mcp] status %s\n", b);
    } else {
        Serial.printf("[mcp] unknown tool: %s\n", name);
        mcpToolError(id, "设备不支持这个操作");
    }
}

static void xzHandleText(const char *js) {
    Serial.printf("[xz] <- %s\n", js);
    JsonDocument doc;
    if (deserializeJson(doc, js)) return;
    const char *type = doc["type"] | "";
    if (!strcmp(type, "hello")) {
        xzHelloed = true;
        snprintf(xzSession, sizeof(xzSession), "%s", (const char *)(doc["session_id"] | ""));
        JsonObject act = doc["activation"];
        if (!act.isNull()) {
            snprintf(xzActCode, sizeof(xzActCode), "%s", (const char *)(act["code"] | ""));
            talkStatus = "需要激活";
            talkClear();
            pushTalkLine("设备未激活，请在", 0);
            pushTalkLine("xiaozhi.me 绑定设备", 0);
            char b[32];
            snprintf(b, sizeof(b), "验证码 %s", xzActCode);
            pushTalkLine(b, 0);
            pushTalkLine("绑定后短按BOOT重试", 0);
        } else {
            talkStatus = "云端已连接";
            talkClear();
            pushTalkLine("云端已连接，说话试试", 0);
            audioBegin();
            if (mode == MODE_TALK) {
                xzSendTxt("{\"type\":\"listen\",\"state\":\"start\",\"mode\":\"auto\"}");
                Serial.println("[xz] listen start (talk)");
            } else {
                Serial.println("[xz] ready (clock: local wake, no uplink)");
            }
        }
    } else if (!strcmp(type, "mcp")) {
        // MCP：initialize / tools.list / tools.call
        JsonObject p = doc["payload"];
        int id = p["id"] | 0;
        const char *method = p["method"] | "";
        if (!strcmp(method, "initialize")) {
            char b[220];
            snprintf(b, sizeof(b),
                     "{\"type\":\"mcp\",\"payload\":{\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{\"protocolVersion\":"
                     "\"2024-11-05\",\"capabilities\":{},\"serverInfo\":{\"name\":\"esp32s3-tft\",\"version\":\"1.0\"}}}}",
                     id);
            xzSendTxt(b);
            Serial.println("[xz] mcp initialize replied");
        } else if (!strcmp(method, "tools/list")) {
            mcpToolList(id);
            Serial.println("[xz] mcp tools/list replied");
        } else if (!strcmp(method, "tools/call")) {
            const char *nm = p["params"]["name"] | "";
            JsonVariant args = p["params"]["arguments"];
            mcpToolCall(id, nm, args);
        }
    } else if (!strcmp(type, "stt")) {
        const char *t = doc["text"] | "";
        if (*t) {
            Serial.printf("[xz] stt: %.60s\n", t);
            lastTalkActMs = millis();
            if (mode == MODE_TALK) {
                pushTalkText(t, 1);
                if (isStopCmd(t)) { xzReqExit = true; Serial.println("[wake] 收到停止指令"); }
            } else if (isWakeWord(t)) {
                // 时钟页听到“你好小智”：记下这句话，交给 loop 切到对话页
                strncpy(pendingUserTxt, t, sizeof(pendingUserTxt) - 1);
                pendingUserTxt[sizeof(pendingUserTxt) - 1] = 0;
                xzReqEnter = true;
                Serial.println("[wake] 你好小智 -> 进入对话");
            }
        }
    } else if (!strcmp(type, "tts")) {
        const char *t = doc["text"] | "";
        const char *st = doc["state"] | "";
        // 刚被唤醒、桌面还没切过去的那几十毫秒，也算“在对话”，别把回应掐掉
        bool talking = (mode == MODE_TALK) || xzReqEnter;
        if (*t && talking) {
            Serial.printf("[xz] tts(%s): %.60s\n", st, t);
            // 云端 sentence_start 和 sentence_end 都会带 text，只在 sentence_start（或没给 state）时入库，
            // 这就是之前气泡里同一句出现两遍的原因
            if (!strcmp(st, "sentence_start") || st[0] == 0) pushTalkText(t, 0);
        }
        if (!strcmp(st, "start")) {
            if (talking) { lastTalkActMs = millis(); talkStatus = "小智正在回答"; talkDirty = true; ttsPlaying = true; playPrebuf = true; playStartMs = millis(); }
            else xzNeedAbort = true;       // 时钟页：不想让它自己说，直接打断
        }
        else if (!strcmp(st, "stop")) {
            talkStatus = "云端已连接";
            talkDirty = true;
            ttsPlaying = false;
            micMuteUntil = millis() + 900;   // 说完再屏蔽 0.9s，吃掉喇叭余音和房间混响
            // 回答结束，重新开启一轮自动倾听
            if (xzUp && xzHelloed) xzSendTxt("{\"type\":\"listen\",\"state\":\"start\",\"mode\":\"auto\"}");
        }
        else if (!strcmp(st, "sentence_start")) {
            if (talking) { ttsPlaying = true; lastTalkActMs = millis(); }
        }
    }
}

static bool xzConnect() {
    uint8_t mac[6];
    WiFi.macAddress(mac);
    snprintf(xzDevId, sizeof(xzDevId), "%02x:%02x:%02x:%02x:%02x:%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    snprintf(xzCliId, sizeof(xzCliId), "%02x%02x%02x%02x%02x%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    xzs.setInsecure();
    xzs.setTimeout(8000);
    if (!xzs.connect("api.tenclass.net", 443, 8000)) {
        Serial.println("[xz] tcp/tls fail");
        return false;
    }

    uint8_t key[16];
    for (int i = 0; i < 16; i++) key[i] = (uint8_t)(esp_random() & 0xFF);
    unsigned char b64[40];
    size_t b64len = 0;
    mbedtls_base64_encode(b64, sizeof(b64), &b64len, key, 16);
    b64[b64len] = 0;

    String req = "GET /xiaozhi/v1/ HTTP/1.1\r\n";
    req += "Host: api.tenclass.net\r\n";
    req += "Upgrade: websocket\r\n";
    req += "Connection: Upgrade\r\n";
    req += "Sec-WebSocket-Key: " + String((char *)b64) + "\r\n";
    req += "Sec-WebSocket-Version: 13\r\n";
    req += "Authorization: Bearer test-token\r\n";
    req += "Protocol-Version: 1\r\n";
    req += "Device-Id: " + String(xzDevId) + "\r\n";
    req += "Client-Id: " + String(xzCliId) + "\r\n\r\n";
    xzs.print(req);

    String resp;
    uint32_t t0 = millis();
    while (millis() - t0 < 8000) {
        while (xzs.available()) {
            char c = (char)xzs.read();
            resp += c;
        }
        if (resp.endsWith("\r\n\r\n")) break;
        delay(5);
    }
    int nl = resp.indexOf("\r\n");
    Serial.printf("[xz] handshake: %s\n", nl > 0 ? resp.substring(0, nl).c_str() : resp.c_str());
    if (resp.indexOf(" 101 ") < 0) {
        xzs.stop();
        return false;
    }
    rxLen = 0;
    xzUp = true;
    xzSendTxt(XZ_HELLO);
    Serial.println("[xz] hello sent");
    return true;
}

static void xzPump() {
    if (!xzUp) return;
    static uint32_t lastPing = 0;
    if (millis() - lastPing > 15000) {          // 保活，避免长时间静默被服务端断开
        lastPing = millis();
        xzSendFrame(0x9, nullptr, 0);
    }
    if (!xzs.connected()) {
        Serial.printf("[xz] peer closed heap=%u\n", ESP.getFreeHeap());
        xzs.stop();
        xzUp = false;
        xzHelloed = false;
        return;
    }
    while (xzs.available()) {
        if (rxLen >= sizeof(rxBuf)) { rxLen = 0; break; }
        int n = xzs.read(rxBuf + rxLen, sizeof(rxBuf) - rxLen);
        if (n <= 0) break;
        rxLen += n;
    }
    size_t off = 0;
    while (rxLen - off >= 2) {
        uint8_t op = rxBuf[off] & 0x0F;
        bool masked = (rxBuf[off + 1] & 0x80) != 0;
        uint64_t plen = rxBuf[off + 1] & 0x7F;
        size_t hl = 2;
        if (plen == 126) {
            if (rxLen - off < 4) break;
            plen = ((uint64_t)rxBuf[off + 2] << 8) | rxBuf[off + 3];
            hl = 4;
        } else if (plen == 127) {
            if (rxLen - off < 10) break;
            plen = 0;
            for (int i = 0; i < 8; i++) plen = (plen << 8) | rxBuf[off + 2 + i];
            hl = 10;
        }
        uint8_t mk[4] = {0, 0, 0, 0};
        if (masked) {
            if (rxLen - off < hl + 4) break;
            memcpy(mk, rxBuf + off + hl, 4);
            hl += 4;
        }
        if (rxLen - off < hl + plen) break;
        uint8_t *p = rxBuf + off + hl;
        if (masked) for (size_t i = 0; i < plen; i++) p[i] ^= mk[i & 3];
        if (op == 0x1) {
            char t[700];
            size_t c = plen < sizeof(t) - 1 ? plen : sizeof(t) - 1;
            memcpy(t, p, c);
            t[c] = 0;
            xzHandleText(t);
        } else if (op == 0x2) {
            if (mode != MODE_TALK && !xzReqEnter) {         // 时钟页：不播，也不让状态变“正在回答”
                xzNeedAbort = true;
                off += hl + plen;
                continue;
            }
            ttsPlaying = true;
            lastTalkActMs = millis();
            micMuteUntil = millis() + 400;   // 播放中 + 余音，上行屏蔽麦克风
            if (playQ && plen > 0) {
                PlayFrame f;
                f.len = (uint16_t)(plen > 256 ? 256 : plen);
                memcpy(f.data, p, f.len);
                // 队列满时不能丢帧（丢了就是一句里缺半个字），改成阻塞等播放任务腾位置，
                // 顺带动起 TCP 背压，让服务端按我们播放速度发
                if (xQueueSend(playQ, &f, pdMS_TO_TICKS(200)) != pdTRUE) {
                    static uint16_t drops = 0;
                    drops++;
                    if (drops % 10 == 1) Serial.printf("[aud] queue full, dropped=%u\n", drops);
                }
            }
        } else if (op == 0x8) {
            char why[64] = {0};
            size_t c = plen < sizeof(why) - 1 ? plen : sizeof(why) - 1;
            memcpy(why, p, c);
            Serial.printf("[xz] close frame code=%d %s\n", (int)plen >= 2 ? ((p[0] << 8) | p[1]) : -1, why);
            xzs.stop();
            xzUp = false;
            xzHelloed = false;
        } else if (op == 0x9) {
            xzSendFrame(0xA, p, plen);
        } else if (op == 0xA) {
            Serial.println("[xz] pong");
        }
        off += hl + plen;
    }
    if (off > 0) {
        memmove(rxBuf, rxBuf + off, rxLen - off);
        rxLen -= off;
    }
    // 时钟页听到云端要说话：发 abort 打断，随后恢复自动倾听
    if (xzNeedAbort) {
        xzNeedAbort = false;
        static uint32_t lastAbortMs = 0;          // 一次回答只打断一次，别把连接搞崩
        if (millis() - lastAbortMs > 4000) {
            lastAbortMs = millis();
            xzSendTxt("{\"type\":\"abort\"}");
            xzAbortMs = millis();
            Serial.println("[xz] abort (clock mode)");
        }
    } else if (xzAbortMs && millis() - xzAbortMs > 1500) {
        xzAbortMs = 0;
        if (mode == MODE_TALK && xzUp && xzHelloed) xzSendTxt("{\"type\":\"listen\",\"state\":\"start\",\"mode\":\"auto\"}");
    }
}

// 语音链路常驻任务：收发网络 + 上行队列都放这里，和屏幕刷新彻底解耦，
// 这样时钟页一边刷新也能一边听“你好小智”
static TaskHandle_t xzTaskH = nullptr;
static volatile bool xzRun = false;
static volatile bool xzWant = false;   // 只有要对话时才连云端，时钟页不占 TLS 内存
static uint32_t xzResetMs = 0;      // 到点强制重连，换一条干净的会话
static void xzTaskBody(void *) {
    while (xzRun) {
        if (WiFi.status() == WL_CONNECTED) {
            if (xzResetMs && (int32_t)(millis() - xzResetMs) >= 0) {
                xzResetMs = 0;
                Serial.println("[xz] reset session");
                xzs.stop();
                xzUp = false;
                xzHelloed = false;
                xzLastTry = millis() - 7000;   // 立刻重连，不等节流
            }
            if (!xzUp) {
                if (xzWant && millis() - xzLastTry > 8000) { xzLastTry = millis(); xzConnect(); }
            } else {
                xzPump();
                if (audQ) {
                    AudFrame f;
                    int sent = 0;
                    while (sent < 4 && xQueueReceive(audQ, &f, 0) == pdTRUE) {
                        if (xzUp && xzHelloed) { xzSendFrame(0x2, f.data, f.len); upFrames++; upBytes += f.len; }
                        sent++;
                    }
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(3));
    }
    xzTaskH = nullptr;
    vTaskDelete(nullptr);
}

// ---------------- 联网 / 天气 ----------------
static bool wifiConnect(uint32_t timeoutMs) {
    if (WiFi.status() == WL_CONNECTED) { wifiOk = true; return true; }
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < timeoutMs) delay(200);
    wifiOk = (WiFi.status() == WL_CONNECTED);
    if (wifiOk) Serial.printf("[wifi] connected ip=%s rssi=%d\n",
                              WiFi.localIP().toString().c_str(), WiFi.RSSI());
    else Serial.println("[wifi] connect failed");
    return wifiOk;
}

static bool fetchWeather() {
    if (WiFi.status() != WL_CONNECTED) return false;
    char url[320];
    snprintf(url, sizeof(url),
             "http://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f"
             "&current=temperature_2m,relative_humidity_2m,weather_code"
             "&daily=temperature_2m_max,temperature_2m_min&timezone=Asia%%2FShanghai&forecast_days=1",
             LATITUDE, LONGITUDE);
    WiFiClient client;                 // 明文 HTTP：省下 TLS 那 40 多 KB
    client.setTimeout(10);
    HTTPClient http;
    http.setConnectTimeout(8000);
    http.setTimeout(10000);
    if (!http.begin(client, url)) return false;
    int code = http.GET();
    if (code != HTTP_CODE_OK) { Serial.printf("[wx] http %d\n", code); http.end(); return false; }
    String payload = http.getString();
    http.end();

    JsonDocument doc;
    if (deserializeJson(doc, payload)) { Serial.println("[wx] json error"); return false; }
    wx.temp = doc["current"]["temperature_2m"] | NAN;
    wx.rh   = doc["current"]["relative_humidity_2m"] | -1;
    wx.code = doc["current"]["weather_code"] | -1;
    wx.tmax = doc["daily"]["temperature_2m_max"][0] | NAN;
    wx.tmin = doc["daily"]["temperature_2m_min"][0] | NAN;
    wx.valid = isfinite(wx.temp);
    struct tm now;
    if (getLocalTime(&now, 0))
        snprintf(wx.updated, sizeof(wx.updated), "%02d:%02d", now.tm_hour, now.tm_min);
    Serial.printf("[wx] %.1fC rh=%d code=%d H=%.1f L=%.1f\n",
                  wx.temp, wx.rh, wx.code, wx.tmax, wx.tmin);
    return wx.valid;
}

// ---------------- 按键 ----------------
struct Key {
    int pin; bool down = false; bool longFired = false; uint32_t tDown = 0;
    void begin(int p) { pin = p; pinMode(pin, INPUT_PULLUP); }
    void markLong() { longFired = true; }   // 外部接管长按，避免松手再补一次短按
    uint32_t heldMs() const { return down ? millis() - tDown : 0; }
    // 0=无 1=短按 2=长按（按住时触发一次）
    int poll() {
        bool d = (digitalRead(pin) == LOW);
        uint32_t m = millis();
        if (d && !down) { down = true; tDown = m; longFired = false; }
        else if (d && down && !longFired && m - tDown >= 700) { longFired = true; return 2; }
        else if (!d && down) {
            down = false;
            if (!longFired && m - tDown >= 30) return 1;
        }
        return 0;
    }
};
static Key kBoot, kL, kR;

static void applyBrightness() {
    int pct = bright;
    if (pct < 1) pct = 1;
    if (pct > 100) pct = 100;
    ledcWrite(TFT_BL, pct * 255 / 100);
}

// 注意：语音链路（麦克风 / 语音任务 / 云端连接）是常驻的，进对话页只切界面，
// 这样时钟页也能一直听“你好小智”，退出对话也不用重连
static void enterTalk() {
    mode = MODE_TALK;
    wakeStop();                  // 把 ~23KB 让给 TLS
    xzWant = true;
    xzLastTry = millis() - 9000; // 立刻连，别等节流
    talkEnterMs = millis();
    lastTalkActMs = millis();
    micLevel = 0; micHold = 0; micSkip = 8;
    ttsPlaying = false;
    talkClear();
    talkStatus = xzHelloed ? "云端已连接" : "正在连接云端…";
    if (pendingUserTxt[0]) {
        pushTalkText(pendingUserTxt, 1);
        pendingUserTxt[0] = 0;
    } else {
        pushTalkText(xzHelloed ? "在呢，你说" : "正在连接云端，稍等一下…", 0);
    }
    talkDirty = true;
    // 云端长时间没有交互会静默结束倾听，进对话页时重新开一轮，避免“说话没反应”
    if (xzUp && xzHelloed) {
        xzSendTxt("{\"type\":\"listen\",\"state\":\"start\",\"mode\":\"auto\"}");
        Serial.println("[xz] re-arm listen (talk)");
    }
    Serial.println("[talk] enter");
}
static void exitTalk() {
    mode = MODE_CLOCK;
    xzWant = false;
    wakeReset();
    wakeRebuildMs = millis() + 2500;   // 等云端连接彻底关掉再重建模型
    ttsPlaying = false;
    micMuteUntil = 0;
    if (playQ) xQueueReset(playQ);       // 打断播报，别把声音带到时钟页
    xzNeedAbort = true;
    xzResetMs = millis() + 1200;          // 说完就换新会话，云端不会一直累加上下文
    Serial.println("[talk] exit");
}
static void exitMenu() {
    prefs.begin("clock", false);
    prefs.putUChar("blp", bright);
    prefs.putUChar("volp", volume);
    prefs.putUChar("ledp", ledFx);
    prefs.putUChar("h12", hour12);
    prefs.end();
    mode = MODE_CLOCK;
    snprintf(toastText, sizeof(toastText), "设置已保存");
    toastUntilMs = millis() + 1600;
    Serial.printf("[menu] saved bl=%u vol=%u led=%u h12=%u\n", bright, volume, ledFx, hour12);
}

static void changeVolume(int d) {
    int v = (int)volume + d;
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    if ((uint8_t)v == volume) return;
    volume = (uint8_t)v;
    talkDirty = true;
    if (mode == MODE_CLOCK) {
        if (volume == 0) { snprintf(toastText, sizeof(toastText), "已静音"); toastUntilMs = millis() + 1600; }
        else showToast("音量 %d", volume);
    }
}
static void changeBrightness(int d) {
    int b = (int)bright + d;
    if (b < 1) b = 1;
    if (b > 100) b = 100;
    if ((uint8_t)b == bright) return;
    bright = (uint8_t)b;
    applyBrightness();
}

// ---------------- setup / loop ----------------
void setup() {
    Serial.begin(115200);
    delay(1500);
    Serial.println("\n[boot] xiaozhi space clock (cn)  keys: BOOT=0 L=38 R=39");
    Serial.printf("[boot] rst=%d heap=%u psram=%u\n", (int)esp_reset_reason(), ESP.getFreeHeap(), (unsigned)ESP.getPsramSize());

    prefs.begin("clock", false);
    uint8_t cfgv = prefs.getUChar("cfgv", 0);
    bright = prefs.getUChar("blp", 50);
    volume = prefs.getUChar("volp", 70);
    ledFx  = prefs.getUChar("ledp", 1);
    if (ledFx > 1) ledFx = 1;
    hour12 = prefs.getUChar("h12", 0);
    if (hour12 > 1) hour12 = 0;
    if (cfgv < 2) {              // 老固件存的是 60，按新默认值改成 50（只做一次，之后用户自己调的值保留）
        bright = 50;
        prefs.putUChar("blp", bright);
        prefs.putUChar("cfgv", 2);
    }
    prefs.end();
    if (bright < 1) bright = 1;
    if (bright > 100) bright = 100;
    if (volume > 100) volume = 100;

    pinMode(TFT_BL, OUTPUT);
    tft.init();
    tft.setRotation(0);
    ledcAttach(TFT_BL, 20000, 8);
    applyBrightness();

    spr.setColorDepth(16);
    if (!spr.createSprite(240, 320)) {
        Serial.println("[err] sprite alloc failed");
        tft.fillScreen(TFT_RED);
        return;
    }
    u8f.begin(spr);
    u8f.setFontMode(1);          // 1 = 透明背景（库内 setFont 会重置，需在每次 setFont 后再设）
    u8f.setBackgroundColor(C_PANEL);
    spr.setTextDatum(TL_DATUM);

    initStars();
    nextBlinkMs = millis() + 2000;

    kBoot.begin(PIN_BOOT);
    kL.begin(PIN_KEY_L);
    kR.begin(PIN_KEY_R);

    if (wifiConnect(20000)) configTime(TZ_OFFSET, 0, "ntp.aliyun.com", "ntp.tencent.com", "pool.ntp.org");
    lastWeatherMs = millis() - WEATHER_INTERVAL_MS;

    // 语音链路常驻：麦克风 + 编解码任务 + 云端连接，时钟页也在听“你好小智”
    micBegin();
    audioBegin();
    wakeBegin();          // 离线唤醒：本地 WakeNet9，识别“你好小智”不发一个字节
    xzRun = true;
    if (xTaskCreatePinnedToCore(xzTaskBody, "xzLink", 12288, nullptr, 2, &xzTaskH, 1) != pdPASS) {
        Serial.println("[xz] task create failed");
        xzTaskH = nullptr;
        xzRun = false;
    }
    Serial.printf("[boot] voice resident mic=%d heap=%u\n", (int)micOn, ESP.getFreeHeap());

    snprintf(toastText, sizeof(toastText), "短按BOOT对话  长按设置");
    toastUntilMs = millis() + 6000;
    Serial.printf("[cfg] bl=%u vol=%u\n", bright, volume);
}

void loop() {
    uint32_t ms = millis();

    // 对话结束 → 断链 → 重建离线唤醒模型（和 TLS 不同时占内存）
    if (wakeRebuildMs && mode == MODE_CLOCK && (int32_t)(ms - wakeRebuildMs) >= 0) {
        wakeRebuildMs = 0;
        if (!wnReady) wakeBegin();
    }

    // ---- 串口调试命令：t=进对话  x=退出 ----
    while (Serial.available()) {
        int c = Serial.read();
        if (c == 't' && mode != MODE_TALK) enterTalk();
        else if (c == 'x' && mode == MODE_TALK) { Serial.println("[talk] exit by serial"); exitTalk(); }
        else if (c == 'u') { uplinkMode = (uplinkMode + 1) % 3; Serial.printf("[dbg] uplinkMode=%d\n", uplinkMode); }
        else if (c == 'w') {   // 模拟听到“你好小智”
            strncpy(pendingUserTxt, "你好小智", sizeof(pendingUserTxt) - 1);
            xzReqEnter = true;
            Serial.println("[dbg] sim wake");
        }
        else if (c == 's') {   // 模拟听到停止指令
            if (mode == MODE_TALK) { xzReqExit = true; Serial.println("[dbg] sim stop"); }
        }
        else if (c == 'p') { Serial.printf("[dbg] tone vol=%d\n", (int)volume); playTestTone(); }
        else if (c == 'j' || c == 'k') {   // 唤醒阈值微调：j 更灵敏 / k 更严格
            wnTh += (c == 'k') ? 0.03f : -0.03f;
            if (wnTh < 0.30f) wnTh = 0.30f;
            if (wnTh > 0.90f) wnTh = 0.90f;
            if (wnReady && wnIface && wnData) wnIface->set_det_threshold(wnData, wnTh, 1);
            Serial.printf("[wn] threshold=%.3f\n", wnTh);
        }
        else if (c == 'm') {   // 自测 MCP 工具（亮度 40% / 音量 70%）
            JsonDocument d1; deserializeJson(d1, "{\"brightness\":40}");
            mcpToolCall(900, "self.screen.set_brightness", d1.as<JsonVariant>());
            JsonDocument d2; deserializeJson(d2, "{\"volume\":70}");
            mcpToolCall(901, "self.audio_speaker.set_volume", d2.as<JsonVariant>());
            JsonDocument d3; deserializeJson(d3, "{}");
            mcpToolCall(902, "self.get_device_status", d3.as<JsonVariant>());
            Serial.printf("[dbg] mcp self-test done bl=%d vol=%d\n", bright, volume);
        }
    }

    // ---- 按键 ----
    int b = kBoot.poll(), l = kL.poll(), r = kR.poll();
    if (b == 2) {
        if (mode == MODE_CLOCK) { mode = MODE_MENU; menuRow = 0; menuIdleMs = ms; Serial.println("[menu] enter"); }
        else if (mode == MODE_MENU) exitMenu();
        else if (mode == MODE_TALK) { Serial.println("[talk] exit by BOOT(long)"); exitTalk(); }
    } else if (b == 1) {
        if (mode == MODE_CLOCK) enterTalk();
        else if (mode == MODE_MENU) { menuRow = (uint8_t)((menuRow + 1) % 4); menuIdleMs = ms; }
        else if (mode == MODE_TALK) { Serial.println("[talk] exit by BOOT(short)"); exitTalk(); }
    }
    // 长按连调：按住左右键超过 350ms 后每 70ms 走一格，按越久走得越快
    static uint32_t lastRepMs = 0;
    Key *repKey = nullptr;
    int repDir = 0;
    if (kL.down && kL.heldMs() >= 350) { repKey = &kL; repDir = +1; }
    else if (kR.down && kR.heldMs() >= 350) { repKey = &kR; repDir = -1; }
    bool repeated = false;
    if (repKey) {
        uint32_t iv = repKey->heldMs() > 2000 ? 30 : (repKey->heldMs() > 1000 ? 50 : 70);
        if (ms - lastRepMs >= iv) {
            lastRepMs = ms;
            repKey->markLong();
            repeated = true;
            if (mode == MODE_MENU) {
                menuIdleMs = ms;
                if (menuRow == 0) changeBrightness(repDir * 2);
                else if (menuRow == 1) changeVolume(repDir * 2);
                // 第三项是开关，长按不连发
            } else if (mode == MODE_CLOCK || mode == MODE_TALK) {
                changeVolume(repDir * 2);
            }
        }
    }
    if (mode == MODE_MENU) {
        int d = (l == 1) ? 1 : (r == 1) ? -1 : 0;
        if (d && !repeated) {
            menuIdleMs = ms;
            if (menuRow == 0) changeBrightness(d);
            else if (menuRow == 1) changeVolume(d);
            else if (menuRow == 2) {     // 灯效开关：左右任意方向都是切换
                ledFx = ledFx ? 0 : 1;
                if (!ledFx) { spkLevel = 0; ledShow(0, 0, 0); }
                Serial.printf("[menu] ledFx=%d\n", (int)ledFx);
            } else {                     // 时间制式：左右任意方向都是切换
                hour12 = hour12 ? 0 : 1;
                Serial.printf("[menu] hour12=%d\n", (int)hour12);
            }
        }
        if (ms - menuIdleMs > 20000) exitMenu();
    } else if (!repKey) {
        if (l == 1) changeVolume(1);
        if (r == 1) changeVolume(-1);
    }

    // ---- 联网 / 时间 / 天气 ----
    if (WiFi.status() != WL_CONNECTED) {
        wifiOk = false;
        static uint32_t lastTry = 0;
        if (ms - lastTry > 15000) { lastTry = ms; wifiConnect(8000); }
    } else {
        wifiOk = true;
    }
    if (WiFi.status() == WL_CONNECTED && (!wx.valid || ms - lastWeatherMs > WEATHER_INTERVAL_MS)) {
        lastWeatherMs = ms;
        if (fetchWeather()) happyUntilMs = ms + 2500;
    }
    if (ms > nextBlinkMs) {
        blinkEndMs = ms + 160;
        nextBlinkMs = ms + 2600 + (esp_random() % 3800);
    }

    // ---- 唤醒 / 退出请求（由语音任务侧置位） ----
    if (xzReqEnter) {
        xzReqEnter = false;
        if (mode == MODE_CLOCK) enterTalk();
    }
    if (xzReqExit) {
        xzReqExit = false;
        if (mode == MODE_TALK) exitTalk();
    }

    // ---- 渲染 ----
    ledUpdate(ms);
    if (mode == MODE_TALK) {
        // 15 秒没有新的对话活动就退回时钟页（正在说话/播放时不算空闲）
        // 注意用有符号差值：enterTalk 刚写入的时间戳可能比本轮的 ms 还新，无符号相减会溢出成
        // 42 亿毫秒、被误判成“空闲超时”，表现就是刚进对话页立刻弹回时钟页
        int32_t idle = (int32_t)(millis() - lastTalkActMs);
        if (idle < 0) idle = 0;
        if ((!ttsPlaying && idle > 15000) || idle > 25000) {
            Serial.printf("[talk] idle %ldms -> clock\n", (long)idle);
            exitTalk();
        }
        // 只在内容变化时重绘；空闲时也不刷动画，整屏 pushSprite 会占 loop 几十毫秒，
        // 期间读不到网络帧，播放队列被抽空就是那一下卡顿
        bool needDraw = talkDirty || (ms - lastFrameMs >= (ttsPlaying ? 500 : 300));
        if (needDraw) {
            talkDirty = false;
            lastFrameMs = ms;
            renderTalk(ms);
        }
        // 电平条单独高频刷新（只画 220x8 的一小块，几乎不占时间）
        static uint32_t lastBarMs = 0;
        if (ms - lastBarMs >= 40) { lastBarMs = ms; drawMicBar(); }
        static uint32_t lastHb = 0;
        if (ms - lastHb > 5000) { lastHb = ms; Serial.printf("[hb] talk heap=%u xz=%d lv=%d peak=%d\n", ESP.getFreeHeap(), (int)xzUp, micLevel, micPeak); }
    } else if (ms - lastFrameMs >= 50) {
        lastFrameMs = ms;
        struct tm t;
        bool timeOk = getLocalTime(&t, 0);
        if (mode == MODE_CLOCK) renderClock(t, timeOk, ms);
        else renderMenu(ms);
        // 时钟页诊断心跳：麦有没有响、上行帧有没有在发
        static uint32_t lastChb = 0;
        if (ms - lastChb > 10000) {
            lastChb = ms;
            static uint32_t lastSmp = 0, lastSmpMs = 0;
            uint32_t sps = (ms - lastSmpMs) ? (micSamples - lastSmp) * 1000 / (ms - lastSmpMs) : 0;
            lastSmp = micSamples; lastSmpMs = ms;
            Serial.printf("[hb] clock heap=%u xz=%d lv=%d peak=%d up=%u avg=%u mute=%d sps=%u wn=%u hit=%u\n",
                          ESP.getFreeHeap(), (int)xzUp, micLevel, micPeak, (unsigned)upFrames,
                          (unsigned)(upBytes / (upFrames ? upFrames : 1)),
                          (int)(ttsPlaying || (int32_t)(millis() - micMuteUntil) < 0), (unsigned)sps,
                          (unsigned)wnScans, (unsigned)wnHits);
        }
    }

    delay(2);
}

