# ESP32-S3 扩音器 / 桌面终端 —— 硬件与 VS Code 配置手册

> 本机实测环境：Windows DESKTOP-PQUB9CU，所有软件与工程都在 D 盘。
> 工程目录：`D:\Dev\PlatformIO\projects\esp32s3-tft`

---

## 1. 主控板

| 项目 | 参数 |
| --- | --- |
| 芯片 | ESP32-S3（rev 0.2），双核 Xtensa LX7，最高 240 MHz |
| Flash | 16 MB，QIO 模式 |
| PSRAM | 8 MB，Octal（OPI） |
| MAC | `d0:cf:13:16:cf:14` |
| 板型 | 兼容 `esp32-s3-devkitc-1`，原厂固件为小智 `bread-compact-wifi-lcd` |
| 串口 | USB-SERIAL CH340 → **COM3**（波特率 115200） |
| 供电 | USB 5V；带喇叭时建议 5V/1A 以上独立供电 |

关键点：**必须显式打开 16MB Flash 和 Octal PSRAM**，否则 PSRAM 报 0KB、固件只能用到 4MB。

```ini
board_upload.flash_size = 16MB
board_build.arduino.memory_type = qio_opi
board_build.f_cpu = 240000000L
```

---

## 2. 显示屏：2.4 寸 ST7789（240×320，SPI）

| 信号 | ESP32-S3 引脚 | 说明 |
| --- | --- | --- |
| SDA / MOSI | GPIO 47 | 数据 |
| SCL / SCLK | GPIO 21 | 时钟 |
| CS | GPIO 41 | 片选 |
| DC | GPIO 40 | 数据/命令 |
| RST | GPIO 45 | 复位 |
| BL | GPIO 42 | 背光，高电平点亮 |
| VCC | 3V3 | |
| GND | GND | |
| MISO | 不接 | 只写不读 |

必须同时满足的三个显示参数（否则花屏 / 颜色反 / 黑屏）：

- `-DUSE_HSPI_PORT`：这块板的屏走 HSPI，不指定会点不亮
- `-DTFT_RGB_ORDER=TFT_BGR`：面板是 BGR 排列，用默认 RGB 会红蓝互换
- `-DTFT_INVERSION_ON`：ST7789 需要开反显

**背光坑**：GPIO42 必须先手动拉高再 `tft.init()`，否则初始化时会被当普通 GPIO 复位成低电平，屏幕全黑。

```cpp
pinMode(TFT_BL, OUTPUT);
digitalWrite(TFT_BL, HIGH);
tft.init();
tft.setRotation(0);      // 竖屏 240 宽 × 320 高
```

SPI 时钟 40 MHz（`-DSPI_FREQUENCY=40000000`）。

---

## 3. 音频：INMP441 麦克风 + MAX98357A 功放

### 3.1 接线

**INMP441（I2S 数字麦，I2S0 接收）**

| 模块引脚 | 接到 | 说明 |
| --- | --- | --- |
| VDD | 3V3 | 只能 3.3V |
| GND | GND | |
| SCK | GPIO 5 | 位时钟 |
| WS | GPIO 4 | 帧时钟 |
| SD | GPIO 6 | 数据输出 → ESP32 的 DIN |
| L/R | GND | 接地 = 左声道（固件只读左声道） |

**MAX98357A（I2S 功放，I2S1 发送）**

| 模块引脚 | 接到 | 说明 |
| --- | --- | --- |
| VIN | 5V（或 3V3） | 5V 更响，注意电流 |
| GND | GND | |
| DIN | GPIO 7 | 数据 |
| BCLK | GPIO 15 | 位时钟 |
| LRC | GPIO 16 | 帧时钟 |
| SD | 3V3 | 拉低会静音 |
| GAIN | 悬空 | 悬空约 9 dB，接地 12 dB，接 VDD 6 dB |
| OUT+ / OUT- | 喇叭 8Ω 1~3W | 两端直推，不要接地 |

**按键**：板载 BOOT 键 = GPIO 0，低电平有效。短按切换音量档，长按（>800ms）静音。

### 3.2 音频链路参数（固件当前值）

| 参数 | 值 |
| --- | --- |
| 采样率 | 16000 Hz，单声道 |
| 每块帧数 | 32 帧（2 ms） |
| I2S DMA | 2 个描述符 × 32 帧 |
| 麦克风格式 | 32bit 左对齐（24bit 有效），`raw >> 8` 取值 |
| 功放格式 | 16bit 立体声，左右声道写同样数据 |
| 实测环路延迟 | 约 4~5 ms（已压到最低） |
| AEC | NLMS，128 抽头（8 ms），μ=0.22 |
| AFC | Goertzel 32 频点（150 Hz~7 kHz）+ 4 个 Q=10 窄带陷波 |
| 频率搬移 | 5 Hz 单边带（31 抽头 Hilbert + 相位递推） |
| AGC | 三档目标 0.05 / 0.09 / 0.14，增益上限 14（自学习可再降） |

---

## 4. 软件环境（全部在 D 盘）

| 组件 | 路径 / 版本 |
| --- | --- |
| VS Code | `D:\Dev\VSCode`（中文界面，插件：PlatformIO IDE） |
| Python | `D:\Dev\Python`（3.12.8） |
| Git | `D:\Dev\Git`（2.56.1，**必须加进 PATH**，PlatformIO 依赖它） |
| PlatformIO Core | `D:\Dev\PlatformIO\core`（环境变量 `PLATFORMIO_CORE_DIR`） |
| 编译平台 | pioarduino `platform-espressif32` **55.03.313**（Arduino core 3.3.13 + ESP-IDF 5.5.6） |
| 库 | TFT_eSPI 2.5.43、ArduinoJson 7.4.3 |

环境变量（系统级，装一次就够）：

```
PLATFORMIO_CORE_DIR = D:\Dev\PlatformIO\core
PATH 追加：D:\Dev\Git\cmd;D:\Dev\Python;D:\Dev\Python\Scripts
```

---

## 5. platformio.ini（可直接复制）

```ini
[env:esp32s3]
platform = https://github.com/pioarduino/platform-espressif32/releases/download/55.03.313/platform-espressif32.zip
board = esp32-s3-devkitc-1
framework = arduino

board_upload.flash_size = 16MB
board_build.arduino.memory_type = qio_opi
board_build.f_cpu = 240000000L

monitor_speed = 115200
upload_speed = 921600

lib_deps =
    bodmer/TFT_eSPI@^2.5.43
    bblanchon/ArduinoJson@^7.0.4

build_flags =
    -DUSER_SETUP_LOADED=1
    -DUSE_HSPI_PORT
    -DST7789_DRIVER=1
    -DTFT_WIDTH=240
    -DTFT_HEIGHT=320
    -DTFT_MISO=-1
    -DTFT_MOSI=47
    -DTFT_SCLK=21
    -DTFT_CS=41
    -DTFT_DC=40
    -DTFT_RST=45
    -DTFT_BL=42
    -DTFT_BACKLIGHT_ON=HIGH
    -DTFT_INVERSION_ON
    -DTFT_RGB_ORDER=TFT_BGR
    -DLOAD_GLCD
    -DLOAD_FONT2
    -DLOAD_FONT4
    -DLOAD_FONT6
    -DLOAD_FONT7
    -DLOAD_FONT8
    -DLOAD_GFXFF
    -DSMOOTH_FONT
    -DSPI_FREQUENCY=40000000
    -DSPI_READ_FREQUENCY=20000000
```

说明：TFT_eSPI 不走库里的 `User_Setup.h`，全部由上面的 `-D` 宏定义（所以必须有 `USER_SETUP_LOADED=1`）。

---

## 6. 编译 / 烧录 / 看日志

```powershell
$env:PLATFORMIO_CORE_DIR = 'D:\Dev\PlatformIO\core'
$env:Path = 'D:\Dev\Git\cmd;' + $env:Path
cd D:\Dev\PlatformIO\projects\esp32s3-tft

# 编译
pio run

# 编译 + 烧录（CH340 在 COM3）
pio run -t upload --upload-port COM3

# 串口日志
pio device monitor -b 115200 -p COM3
```

每次改动 `main.cpp` 的增量编译约 100~120 秒（换 platformio.ini 会整包重编，约 6 分钟）。

**恢复原厂固件**（已备份 16MB 全片镜像）：

```powershell
python D:\Dev\PlatformIO\core\packages\tool-esptoolpy\esptool.py --chip esp32s3 -p COM3 -b 921600 write_flash 0x0 D:\Dev\PlatformIO\backup\esp32s3-original-16MB.bin
```

---

## 7. 已知的坑（都踩过）

1. **5GHz Wi-Fi 连不上**：ESP32-S3 只支持 2.4GHz。名字带 `-5G` 的那个是 5G，要用不带 `-5G` 的 2.4G SSID。
2. **烧录后按键自己乱跳**：esptool 的 DTR/RTS 时序会拉低 GPIO0，被当成按下 BOOT。固件里已加"开机 2.5 秒内忽略按键"。
3. **CPU 默认不是 240MHz**：不设 `board_build.f_cpu` 时音频处理跑不满实时（帧率 380/500，音频持续丢帧，听起来就是"回声+破音"），必须锁 240MHz。
4. **分区表只有 4MB**：16MB Flash 目前只用 3.3MB 给 app。要吃完 16MB 得自己写 `partitions.csv` 并在 platformio.ini 里指定。
5. **LCD 和音频抢 CPU**：波形每 20ms 画一列（只画一列 + 擦一列），不要整屏重绘，否则音频立刻掉帧。
6. **PSRAM 打不开**：`board_build.arduino.memory_type` 必须是 `qio_opi`（Octal），写成 `qio_qspi` 会认不到 8MB。

---

## 8. 工程目录

```
D:\Dev\PlatformIO\projects\esp32s3-tft\
├─ platformio.ini
├─ src\
│  ├─ main.cpp              扩音器固件（波形 + AEC + AFC + 5Hz 频移）
│  ├─ main.clock.cpp.bak    桌面时钟+天气固件备份
│  └─ secrets.h             Wi-Fi SSID / 密码
├─ backup\
│  ├─ esp32s3-original-16MB.bin   原厂全片镜像
│  └─ firmware-clock.bin          时钟固件成品
└─ .pio\build\esp32s3\            编译产物
```

---

## 9. 引脚速查

| GPIO | 用途 |
| --- | --- |
| 0 | BOOT 按键（音量 / 静音） |
| 4 | INMP441 WS |
| 5 | INMP441 SCK |
| 6 | INMP441 SD → DIN |
| 7 | MAX98357A DIN |
| 15 | MAX98357A BCLK |
| 16 | MAX98357A LRC |
| 21 | ST7789 SCLK |
| 40 | ST7789 DC |
| 41 | ST7789 CS |
| 42 | ST7789 背光 |
| 45 | ST7789 RST |
| 47 | ST7789 MOSI |
