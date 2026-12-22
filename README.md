# FocusTimer · 翻面专注计时器

ESP-IDF 工程，仓库根目录就是 `Timer_learning`。当前硬件为第二版 PCB（`SCH_Schematic1_2026-12-20.pdf`）、Waveshare **ESP32-S3-DEV-KIT-N8R8-M**，8MB Flash / 8MB Octal PSRAM；三轴使用 **SC7A20H**。

## 文档入口

| 文档 | 内容 |
| --- | --- |
| [核心模块与配置.md](docs/核心模块与配置.md) | 模块、全部 GPIO、SC7A20H 寄存器、六面映射、预设、阈值、BLE 格式及人工调整方法 |
| [软件架构与设计思路.md](docs/软件架构与设计思路.md) | 启动顺序、任务/队列、完整流程、倒计时规则、屏幕低功耗、NVS/BLE 和串口日志 |
| [待开发功能与潜在问题.md](docs/待开发功能与潜在问题.md) | 模式键、触摸与编辑计划、硬件待验、已知实现边界及下一次联调顺序 |
| [硬件适配修改日志_2026-12-21.md](docs/硬件适配修改日志_2026-12-21.md) | 第二版 PCB 改动及 2026-12-22 最终软件复核、清理记录 |

旧 LIS3DSH 阶段说明、旧双屏面暂停说明、旧计划及重复联调文档已合并清理；需要追溯时查看 Git 历史。

## 当前行为

- 四个计时面静止 **1 秒**自动开始，预设为上 Y+=2、右 X+=10、下 Y−=15、左 X−=20 分钟。
- 运行中晃动或短暂经过其他面保留原任务；另一计时面放稳 1 秒后放弃旧未完成任务，从新预设开始。
- 屏幕朝上（暂定 Z+）静止 **350ms** 后暂停，保留剩余时间；朝下（暂定 Z−）熄背光、停止 UI 刷新，原任务继续，原先暂停则恢复。
- 仅自然完成才累计完整时长和次数并短鸣一次。DONE 不循环；完成后有效运动约 **200ms**，再在计时面放稳 1 秒才开启下一轮。
- NVS 异步保存累计值，BLE 同步到 FocusTimerSync 0.3；手机未连接时继续本地运行。

屏幕真实法向尚未上板校准。模式切换、触摸加减、运行时预设编辑、电量测量和充电状态业务尚未接入。

## 关键接线

| 用途 | GPIO / 参数 |
| --- | --- |
| SC7A20H SDA / SCL / INT1 | **5 / 4 / 6**；地址 **0x19**，WHO_AM_I=0x11、VERSION=0x28 |
| SC09B 触摸 INT | **7**；地址 0x40，目前仅资源预留 |
| LCD CS / MOSI / SCLK / DC / RST | **10 / 11 / 12 / 13 / 14**，SPI 10MHz |
| LCD 电源 / 背光 | **8 / 9**；高有效，背光 PWM 25kHz、默认 30% |
| 蜂鸣 BUZZ_EN | **15**；空闲 LOW、HIGH 约 150ms、恢复 LOW，AO3400A 控制 5V 有源蜂鸣器 |
| EXT1 / EXT2 / EXT3 / EXT4 | **16 / 21 / 39 / 40**，仅资源登记 |

GPIO38 留给板载 RGB；USB、UART0、Flash/PSRAM 相关资源保持预留。完整引脚表见配置文档。

## 构建与软件检查

在已配置 **ESP-IDF 6.1.1** 的终端执行：

```powershell
idf.py build
idf.py -p COMx flash monitor
```

将 COMx 换成开发板 CH343 的实际串口号，日志 115200；底板充电 USB 不用于下载。正常固件在 `menuconfig → SC7A20H input service` 选择 `Normal operation`。

主机回归不连接硬件，可在 Visual Studio 开发者 PowerShell 运行：

```powershell
.\tests\host\run_tests.ps1 -Compiler cl
# 或在已有 GCC 的终端运行：
.\tests\host\run_tests.ps1
```

2026-12-22 最后一次检查：主机 **95 条 PASS**，GCC/Picolibc 配置下 **20 个项目 C 源文件类型/API 检查通过**；隔离目录下 **ESP-Clang 21.1.3 / Newlib 完整构建通过**。本机 GCC 运行受宿主环境限制，未完成 GCC 固件链接验证；没有上板或手机实测。

当前验证固件在 `build/final-review-clang/Timer_learning.bin`，日志及汇总在 `build/final-review-check/`。这些本机构建目录不提交 Git；克隆后请重新构建，使用同一目录内配套的 bootloader、分区表和应用。

## 工作区范围

`components/` 为实现，`main/` 为启动入口，`tests/` 为软件回归和目标检查，`docs/` 为当前维护文档。`build/`、本机编辑器设置和缓存由 `.gitignore` 排除。

`components/lis3dsh/` 仅保留历史源码，当前工程不编译它。`dist/ble_20261214/` 保留早期交付的二进制、日志及校验清单，其中 **旧固件不适用于第二版 PCB**；`mobile/FocusTimerSync-v0.3-debug.apk` 是当前协议对应的手机端。该目录的旧 Markdown 已删除，校验清单同步移除对应条目，其他历史产物不变。

仓库：[Yaonff/FocusTimer](https://github.com/Yaonff/FocusTimer)。
