import datetime
from lunardate import LunarDate

Y0, Y1 = 2020, 2060

cn_days = "初一 初二 初三 初四 初五 初六 初七 初八 初九 初十 十一 十二 十三 十四 十五 十六 十七 十八 十九 二十 廿一 廿二 廿三 廿四 廿五 廿六 廿七 廿八 廿九 三十".split()
month_names = ["正", "二", "三", "四", "五", "六", "七", "八", "九", "十", "冬", "腊"]

cny = []
mask = []
leap = []

for y in range(Y0, Y1 + 1):
    first = LunarDate(y, 1, 1)
    sd = first.to_solar_date()
    cny.append(sd.month * 100 + sd.day)

    # 顺序遍历该农历年的所有月份（含闰月），记录每月天数
    seq = []          # (month, isleap, days)
    m = 1
    while m <= 12:
        d = LunarDate(y, m, 1, False).to_solar_date()
        nxt = (datetime.date(d.year, d.month, d.day) + datetime.timedelta(days=29))
        # 用下个月初反推本月天数更稳妥：找第 m 月 1 号之后的下一个"初一"
        days = None
        for cand in (29, 30):
            t = d + datetime.timedelta(days=cand)
            lt = LunarDate.from_solar_date(t.year, t.month, t.day)
            if lt.day == 1:
                days = cand
                break
        seq.append((m, False, days))
        # 是否有闰 m 月
        try:
            ld = LunarDate(y, m, 1, True).to_solar_date()
            leap_m = m
            days2 = None
            for cand in (29, 30):
                t = ld + datetime.timedelta(days=cand)
                lt = LunarDate.from_solar_date(t.year, t.month, t.day)
                if lt.day == 1:
                    days2 = cand
                    break
            seq.append((m, True, days2))
        except Exception:
            leap_m = 0
        m += 1
    # 若没有闰月，leap() 会抛异常；用总天数校验
    lm = 0
    for (mm, il, dd) in seq:
        if il:
            lm = mm
    assert 0 <= lm <= 12

    mk = 0
    for i, (mm, il, dd) in enumerate(seq):
        assert dd in (29, 30)
        if dd == 30:
            mk |= (1 << i)
    if len(seq) not in (12, 13):
        raise SystemExit(f"year {y} month count {len(seq)}")
    if (len(seq) == 13) != (lm != 0):
        raise SystemExit(f"year {y} leap mismatch {lm} {len(seq)}")
    mask.append(mk)
    leap.append(lm)

# ---------- 校验：随机抽样往返 ----------
import random
random.seed(7)
for _ in range(4000):
    y = random.randint(Y0, Y1)
    d = datetime.date(y, random.randint(1, 12), random.randint(1, 28))
    L = LunarDate.from_solar_date(d.year, d.month, d.day)
    # 用生成的数据反算
    key = L.year
    if not (Y0 <= key <= Y1):
        continue
    i = key - Y0
    start = datetime.date(key, cny[i] // 100, cny[i] % 100)
    off = (d - start).days
    assert off >= 0, (d, key)
    seqlen = 13 if leap[i] else 12
    acc = 0
    got = None
    for k in range(seqlen):
        days = 30 if (mask[i] >> k) & 1 else 29
        if off < acc + days:
            got = (k, off - acc + 1)
            break
        acc += days
    assert got, (d, off)
    k, day = got
    # 把顺序索引换算成月份号
    mnum, isleap = 0, False
    idx = 0
    for mm in range(1, 13):
        if idx == k:
            mnum, isleap = mm, False
            break
        idx += 1
        if leap[i] == mm:
            if idx == k:
                mnum, isleap = mm, True
                break
            idx += 1
    assert mnum == L.month and day == L.day and isleap == bool(L.isLeapMonth), (d, mnum, day, L)

print("check ok")

def fmt_arr(name, vals, per=20):
    out = []
    for i in range(0, len(vals), per):
        out.append("    " + ", ".join(str(v) for v in vals[i:i + per]) + ",")
    return f"static const uint16_t {name}[{len(vals)}] = {{\n" + "\n".join(out) + "\n};"

print(fmt_arr("LUNAR_CNY", cny))
print(fmt_arr("LUNAR_MASK", mask))
print(fmt_arr("LUNAR_LEAP", leap))

# ---------- 24 节气 ----------
sTermInfo = [0, 21208, 42467, 63836, 85337, 107014, 128867, 150921, 173149, 195551,
             218072, 240693, 263343, 285989, 308563, 331033, 353350, 375494,
             397447, 419210, 440795, 462224, 483532, 504758]
names = ["小寒", "大寒", "立春", "雨水", "惊蛰", "春分", "清明", "谷雨", "立夏", "小满", "芒种", "夏至",
         "小暑", "大暑", "立秋", "处暑", "白露", "秋分", "寒露", "霜降", "立冬", "小雪", "大雪", "冬至"]

def term_time(year, n):
    # 基准 1900-01-06 02:05 UTC，单位秒
    sec = 31556925.9747 * (year - 1900) + sTermInfo[n] * 60.0
    base = datetime.datetime(1900, 1, 6, 2, 5, tzinfo=datetime.timezone.utc)
    return base + datetime.timedelta(seconds=sec)

for y in (2025, 2026, 2027):
    row = []
    for n in range(24):
        t = term_time(y, n).astimezone(datetime.timezone(datetime.timedelta(hours=8)))
        row.append(f"{names[n]}{t.month}/{t.day}")
    print(y, " ".join(row))