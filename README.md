# 翻面计时器学习工程

GitHub 仓库：[Yaonff/FocusTimer](https://github.com/Yaonff/FocusTimer)。仓库根目录就是本 ESP-IDF 工程，可克隆后直接在根目录构建。源码、文档、测试及 `dist/ble_20261214/` 交付文件一并保存，`build/` 和本机编辑器配置由 `.gitignore` 排除。

当前硬件（2026-12-16）：**Waveshare ESP32-S3-DEV-KIT-N8R8-M**，模组 ESP32-S3-WROOM-1-N8R8，8MB Quad Flash + 8MB Octal PSRAM，目标仍为 `esp32s3`。PCB 连线、修改原因及原理图差异见 [硬件适配修改日志](docs/硬件适配修改日志_2026-12-16.md)。

当前版本采用计时面静止约 1 秒自动开始：运行中晃动不打断；稳定换到另一计时面放弃未完成任务并启动新预设；只保存自然完成的完整记录。屏幕朝上约 350ms 后暂停，朝下约 350ms 后熄屏并继续原任务。完成后保持 DONE，不自动循环；需要完成后明确离面/运动约 200ms，再在计时面静止 1 秒，才开启下一轮。

| 信号 | 当前 GPIO / 配置 |
| --- | --- |
| 共享 I²C SDA / SCL | **5 / 4**（与旧接线相反） |
| LIS3DSH INT1 / I²C 地址 | 6 / 0x1E；用户已确认继续使用 LIS3DSH |
| LCD CS / MOSI / SCLK / DC / RST | 10 / 11 / 12 / 13 / 14，SPI 10MHz |
| LCD 电源 / 背光 EN/PWM | **8 / 9**，均高有效；SY7200AABC 使用 25kHz，初始亮度 30% |
| 有源蜂鸣器 | **15，低有效** |
| 模式键 / 充电中 / 充满 / 电池 ADC | 2 / 17 / 18 / 1，已登记资源，尚未接入业务 |
| SC09B INT / I²C 地址 | 38 / 0x40；按连线登记，未启用触摸驱动，禁止驱动板载 RGB |

GPIO35～37 留给 PSRAM；GPIO19/20 留给 USB；GPIO43/44 保留 UART0 日志。请使用新固件及新接线，旧 `dist/ble_20261214/` 是历史归档。

**六方向、重新启动条件与人工调整方法见 [软件面与翻面计时](docs/face_mapping_and_pause.md)。** 当前四个 X/Y 面计时，Z+ 暂定为朝上暂停，Z− 暂定为朝下熄屏运行；实际安装方向仍待校准。软件 BOTTOM 与物理屏幕朝下是两个概念。

详细说明见 [翻面计时整合与判断逻辑](docs/flip_timer_integration.md)，其中包含判断阈值、模块职责、UI 布局和上板验收步骤。

本次新增部分见 [BLE 集成、协议与联调说明](docs/ble_integration.md)，包含统计口径、掉电恢复、手机验收步骤和验证边界。

- 输入：LIS3DSH → 六方向与静止检查 → 侧面 1 秒 / 屏面 350ms 确认及运动标记 → 事件总线。
- 业务：app_core/timer_model.c 维护选中侧面、唯一截止时间和完成提醒锁。
- 显示：display_service/timer_ui.c 绘制四边预设、计时数字、状态及旋转图标；lcd_panel 独占 SPI。
- 输出：完成时请求 buzzer_service，通过 GPIO15 低电平触发 3.3V 有源蜂鸣器约 150ms。
- 统计：focus_stats 异步保存累计值；断开手机仍可计时和累计，重新连接后补同步。
- 蓝牙：ble_service 保留原 UUID 和 24 字节协议，使用实际累计值；蓝牙图标显示真实连接/同步状态。

预设对应关系：上 Y+ = 2 分钟、右 X+ = 10 分钟、下 Y− = 15 分钟、左 X− = 20 分钟。映射暂沿用参考工程，安装方向变化时在 components/app_bus/include/timer_config.h 调整。

在已配置的 ESP-IDF 6.1.1 终端执行：

```powershell
idf.py build
idf.py -p COMx flash monitor
```

将 COMx 换成 Windows 设备管理器中 CH343 的实际串口号。底板充电 USB 不提供下载功能，下载和日志使用开发板 USB。朝下关闭背光并停止 UI 刷新，LCD 逻辑供电保持开启；唤醒先完整重绘，再启动背光，计时、记录与 BLE 持续工作。

本次只做软件验证，没有连接硬件或烧录。当前固件位于 `build/pose-rearm-clang/Timer_learning.bin`，使用隔离配置 `build/pose-rearm-clang/sdkconfig`；日志在 `build/pose-rearm-check/`。正常在 ESP-IDF 终端使用根目录 `sdkconfig` 构建即可。不要混用旧 build 目录的 bootloader、分区表与应用。

模式按键、触摸加减和运行时预设编辑入口尚未接入。已确认的编辑规则（进入编辑放弃未完成任务，退出后用新预设重新开始）记在软件面文档，留待这些入口接入。

主机回归入口：tests/host/run_tests.ps1。默认使用 GCC；也支持在 Visual Studio 开发者终端通过 -Compiler cl 使用 MSVC。测试不连接硬件。

此前 docs 中的“连续保持 5 秒”示例、手动＋启动方案及旧的平放保持规则属于历史阶段；当前行为以本说明及 face_mapping_and_pause.md 为准。`dist/ble_20261214/` 为 12 月 14 日的历史交付，当前源码重新构建后的产物位于相应 build 目录。
