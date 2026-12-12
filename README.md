# 小智太空人天气时钟（ESP32-S3 + 2.4" ST7789）

一台自己焊的桌面小设备：平时是「太空人天气时钟」，喊一声「你好小智」就变成语音助手。
固件基于 Arduino（PlatformIO + pioarduino），屏幕 240×320，全中文界面。

## 功能

- **时钟页**：七段大数字时间 + 橙色秒、日期、农历（数字月 + 节气）、实时天气（温度/高低温/湿度/天气图标）、太空人动画（胸前两颗灯每秒交替闪）
- **离线唤醒**：esp-sr WakeNet9，本地识别「你好小智」，时钟页**不上传任何音频**，不消耗云端额度
- **语音对话**：连小智官方服务端（WebSocket + Opus），微信式左右气泡、说话波形、防回声静音
- **离线唤醒与联网错峰**：唤醒后释放唤醒模型、连云端；退出对话后断开连接并重建模型（这块板没有 PSRAM，内存必须省着用）
- **设置菜单**：屏幕亮度、音量（0 = 真静音）、说话灯效开关、12/24 小时制；短按 BOOT 切换、左右键调节、长按连调
- **板载 WS2812 灯效**：小智说话闪蓝、我说话闪粉
- **MCP 工具**：`self.get_device_status` / `self.screen.set_brightness` / `self.audio_speaker.set_volume` / `self.led.set_effect`，可以直接用嘴调亮度、音量、灯效

## 硬件

| 部件 | 型号 | 接线 |
| --- | --- | --- |
| 主控 | ESP32-S3（16MB Flash，无 PSRAM） | — |
| 屏幕 | ST7789 2.4" 240×320 | MOSI 47 / SCLK 21 / CS 41 / DC 40 / RST 45 / BL 42 |
| 麦克风 | INMP441（I2S） | SCK 5 / WS 4 / DIN 6 |
| 功放 | MAX98357A（I2S） | BCLK 15 / LRCK 16 / DOUT 7 |
| 灯 | 板载 WS2812 | GPIO 48 |
| 按键 | BOOT / 左 / 右 | GPIO 0 / 38 / 39 |

音频参数：麦克风 16kHz 单声道 32bit 采样（取 `>>14` 转 16bit），上行 Opus 16k / 60ms 一帧，下行 24k 解码后送 I2S。

## 编译与烧录

需要 PlatformIO Core，`platformio.ini` 里已固定 pioarduino 55.03.313（Arduino core 3.3.13 + IDF 5.5.6）。

```bash
# 1. 配置 Wi-Fi
copy src\secrets.example.h src\secrets.h   # 然后填写 SSID / 密码

# 2. 编译 + 烧录
pio run -t upload --upload-port COM3
```

### 分区与唤醒模型

`partitions_wakenet.csv` 在 16MB flash 尾部切了 1MB 的 `model` 分区（0xD00000），放 esp-sr 的 `wn9_nihaoxiaozhi_tts` 模型。
模型文件不随仓库分发（版权归 Espressif / 小智），需要自己准备并按下面的地址烧进去：

```bash
esptool.py --chip esp32s3 -p COM3 -b 921600 write_flash 0xD00000 srmodels.bin
```

如果只想跑界面、不要语音唤醒，把 `main.cpp` 里 `setup()` 中的 `wakeBegin()` 去掉即可，其余功能不受影响。

## 串口调试命令（115200）

| 键 | 作用 |
| --- | --- |
| `t` / `x` | 手动进 / 出对话页 |
| `w` | 模拟一次「你好小智」唤醒 |
| `s` | 模拟停止指令 |
| `p` | 播 1kHz 试音 |
| `m` | MCP 工具自测（亮度 40 / 音量 70） |
| `u` | 切换上行模式（关 / 正常 / 假数据） |
| `j` / `k` | 唤醒阈值更灵敏 / 更严格（±0.03） |

## 已知限制

- 板子无 PSRAM：整屏 16bit 精灵占 150KB，内存紧张，所以 WakeNet 与 TLS 连接不同时存在；退出对话后约 2.5 秒内唤醒词不响应
- 天气走明文 HTTP（`api.open-meteo.com` 支持），省掉 TLS 那 40 多 KB
- 唤醒阈值默认 0.42（模型自带 0.631），远场可用但偶有误触，可用串口 `j/k` 现场调

## 目录

```
src/main.cpp              主固件（界面 + 语音链路 + 菜单 + 灯效）
src/bigfont.h             26px 日期字库（当前未启用）
partitions_wakenet.csv    自定义分区表（含 model 分区）
tools/                    字库生成、版面预览、串口抓取、各项 patch 脚本
```