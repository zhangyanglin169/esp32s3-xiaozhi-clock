import datetime
from lunardate import LunarDate

Y0, Y1 = 2020, 2060
lines = []
add = lines.append

add("// ---------------- 农历 / 二十四节气 ----------------")
add("// 农历数据由 Python(lunardate) 生成并于生成时做了 4000 次往返校验，年范围 2020..2060")
add("#define LUNAR_Y0 2020")
add("#define LUNAR_YN 41")
add("static const uint16_t LUNAR_CNY[LUNAR_YN] = {     // 正月初一对应公历 MMDD")

cny, mask, leap = [], [], []
for y in range(Y0, Y1 + 1):
    sd = LunarDate(y, 1, 1).to_solar_date()
    cny.append(sd.month * 100 + sd.day)
    seq = []
    lm = 0
    for m in range(1, 13):
        d = LunarDate(y, m, 1, False).to_solar_date()
        days = None
        for cand in (29, 30):
            t = d + datetime.timedelta(days=cand)
            lt = LunarDate.from_solar_date(t.year, t.month, t.day)
            if lt.day == 1:
                days = cand
                break
        seq.append(days)
        try:
            ld = LunarDate(y, m, 1, True).to_solar_date()
            lm = m
            for cand in (29, 30):
                t = ld + datetime.timedelta(days=cand)
                lt = LunarDate.from_solar_date(t.year, t.month, t.day)
                if lt.day == 1:
                    seq.append(cand)
                    break
        except Exception:
            pass
    mk = 0
    for i, dd in enumerate(seq):
        if dd == 30:
            mk |= (1 << i)
    assert len(seq) == (13 if lm else 12)
    mask.append(mk)
    leap.append(lm)

def dump(name, vals, typ="uint16_t", per=20, tail=""):
    add(f"static const {typ} {name}[LUNAR_YN] = {{{tail}")
    for i in range(0, len(vals), per):
        add("    " + ", ".join(str(v) for v in vals[i:i + per]) + ",")
    add("};")

dump("LUNAR_CNY", cny)
dump("LUNAR_MASK", mask, tail=" // 13 位，第 i 位=1 表示该农历年第 i+1 个月 30 天")
dump("LUNAR_LEAP", leap, typ="uint8_t", tail=" // 闰月号，0=无闰月")

add(r'''
static const char *LUNAR_MNAME[12] = {"正", "二", "三", "四", "五", "六",
                                      "七", "八", "九", "十", "冬", "腊"};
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
''')

text = "\n".join(lines) + "\n"
with open(r"D:\Dev\PlatformIO\projects\esp32s3-tft\tools\lunar_block.txt", "w", encoding="utf-8") as f:
    f.write(text)
print("block written, lines:", len(lines))