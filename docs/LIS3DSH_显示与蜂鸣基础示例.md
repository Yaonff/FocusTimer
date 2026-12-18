# LIS3DSH → 屏幕与蜂鸣器基础示例

> 2026-12-14 更新：本文保留原阶段说明。当前已接入抗晃动的四面倒计时、旋转 UI 和归零蜂鸣，现行判断及源码入口见 [翻面计时整合说明](flip_timer_integration.md)。

> 2026-12-16 硬件更新：本文 GPIO7 蜂鸣器、SDA4/SCL5 接线为旧版本。新 PCB 改为 GPIO15 蜂鸣器、SDA5/SCL4，并新增 LCD 电源和背光控制，详见 [硬件适配修改日志](硬件适配修改日志_2026-12-16.md)。

工程：`E:\ESP-IDE\Project\Timer_learning`。这是输入、业务核心和输出服务的联调示例，后续可在这条链路上加入正式计时业务。

## 示例行为

1. 沿用原有 200ms 稳定确认。确认后屏幕显示方向编号 `N=1…6` 和 `X+ / X- / Y+ / Y- / Z+ / Z-`；N 是六方向编号。
2. 从该次稳定确认开始，连续保持 5 秒，核心请求蜂鸣一次：GPIO7 拉低约 150ms，然后恢复高电平。
3. 保持同一稳定姿态不重复蜂鸣。晃动、样本连续性中断或换面后重新确认，再开始一轮 5 秒计时。
4. 未确认方向时显示 `WAITING`；输入故障显示 `FAULT n`。实时状态超过 500ms 未更新时，核心停止显示旧的保持进度，不依据旧数据蜂鸣。

## 模块和数据流

```mermaid
flowchart LR
    LIS["LIS3DSH"] --> INPUT["input_service"]
    INPUT --> BUS["app_bus"]
    BUS --> CORE["app_core：方向与连续稳定时长"]
    CORE -->|最新显示快照| DISPLAY["display_service"]
    DISPLAY --> PANEL["lcd_panel：ST7796 / SPI"]
    CORE -->|一次性请求| BUZZER["buzzer_service：GPIO7 低电平脉冲"]
```

| 位置 | 职责 |
| --- | --- |
| `board` | 集中保存引脚和 SPI 时钟，启动前检查 GPIO 有效且未重叠 |
| `input_service` | 保留已有可靠方向事件和故障补发，新增当前稳定状态的实时报告 |
| `app_core/orientation_demo.c` | 判断本次稳定区间、5 秒门槛、过期状态及是否已经请求过蜂鸣 |
| `display_service` | 接收快照、显示 N 和轴向、保持进度、等待或故障状态 |
| `lcd_panel` | 复用参考工程的 ST7796 初始化和窗口写像素，实现底层驱动隔离 |
| `buzzer_service` | 独立任务执行短脉冲，完成后自行恢复高电平 |

核心不直接操作 SPI 或 GPIO，也不为蜂鸣等待 150ms。屏幕初始化与刷新由显示任务独占执行；显示和蜂鸣完成后在模块内部收尾，不产生额外的 SUCCESS 业务事件。

## 为什么增加实时状态

原有 `APP_EVENT_ORIENTATION_CONFIRMED` 只在确认方向时发送一次，适合保留换面历史，但不能单独证明后面 5 秒始终稳定。

本例新增 `APP_EVENT_ORIENTATION_STATE`：稳定状态改变时尽快报告，正常情况下约每 200ms 更新。载荷包含当前方向及 `stable_since_us`；失稳时方向为 UNKNOWN，重新确认后即使仍是同一面，也会获得新的稳定区间标记。因此丢失一次 UNKNOWN 报告，也不会把两段稳定时间拼接起来。

- **方向确认和故障**：继续走原有可靠投递规则。
- **实时状态**：BUS 满时丢弃本次状态，下一次发送最新值；优先让可靠方向事件先入队。没有新 XYZ 时不伪造稳定进度。
- **显示快照**：容量为 1 的覆盖邮箱，只保留最新界面目标，不持有可变业务对象指针。
- **蜂鸣请求**：一次性命令，成功入队后核心标记本稳定区间已请求；不等待蜂鸣完成，也不反复发送。

核心以单调时间和新鲜样本判断 5 秒，不靠循环次数递增。屏幕的 `BEEP SENT` 表示请求已交给蜂鸣器服务，并非额外的硬件反馈。

## 接线与屏幕参数

屏幕沿用 `projects/st7796-orientation` 的接线和已验证的面板设置。

| 信号 | ESP32-S3 GPIO |
| --- | --- |
| LIS3DSH SDA / SCL / INT1 | 4 / 5 / 6 |
| MH-FMD IO | **7，低电平触发，高电平关闭** |
| ST7796 CS | 10 |
| ST7796 MOSI / DIN_SDA | 11 |
| ST7796 SCLK / WRX_SCL | 12 |
| ST7796 DC | 13 |
| ST7796 RST | 14 |

MH-FMD 与主控共地，模块供电沿用实际模块要求，控制信号须兼容 3.3V GPIO。启动时先将 GPIO7 设为关闭电平，再启动其他服务。

面板为 320×320、4 线 SPI、RGB565。复用参考工程的 `MADCTL=0x40` 镜像修正、红蓝交换及复位序列；SPI 采用 **10MHz**。屏幕手册第 19 页给出的最小写周期为 66ns，本例没有沿用参考倒计时工程的 40MHz。

背光继续使用参考工程的独立恒流供电；当前没有新增背光 GPIO 控制。引脚和红蓝交换可在 `menuconfig → Component config → Focus timer board` 调整。

显示只在启动时清理整个控制器 RAM；之后按方向、文字和进度条局部更新。使用两个约 5KiB 的条带缓冲区，不要求 PSRAM，也不加载图片或完整图形库。SPI 发送在显示任务中同步完成，返回后才复用发送缓冲区。

## 编译和上板验收

先确认 `Component config → LIS3DSH input service` 为 `Normal operation`，保留诊断模式会故意触发输入故障。

```powershell
cd E:\ESP-IDE\Project\Timer_learning
idf.py build
idf.py -p COM12 flash monitor
```

将 COM12 换成实际串口号。正常日志应包含 `BUZZER: ready`、`LCD: ST7796 ready`，稳定达到门槛后出现 `stable for 5s` 和蜂鸣器的 LOW/HIGH 日志。

| 动作 | 验收结果 |
| --- | --- |
| 上电 | GPIO7 关闭，屏幕先等待，随后出现稳定方向编号和轴向 |
| 依次放稳六个方向 | N 分别对应 1…6，轴向与传感器姿态一致 |
| 保持一个方向 | 约 5 秒后响一次约 150ms，继续保持 10 秒不重复响 |
| 保持约 4 秒后晃动，再放回同一面 | 进度重新计算，重新稳定 5 秒后才响 |
| 换到另一面 | 显示新 N，开始新一轮保持计时 |
| 输入失效或故障 | 显示 WAITING 或 FAULT，旧进度不会继续触发蜂鸣 |

已完成验证：13 项输入回归测试、13 项核心示例测试，以及 ESP-IDF 6.1.1 / GCC 的完整构建与镜像大小检查。软件测试不模拟实际 LCD、GPIO 和蜂鸣器；本轮没有自动烧录，上述显示、声音和接线仍需上板确认。

建议阅读顺序：[业务核心](../components/app_core/app_core.c) → [当前倒计时判断](../components/app_core/timer_model.c) → [显示服务](../components/display_service/display_service.c) → [屏幕驱动](../components/lcd_panel/lcd_panel.c) → [蜂鸣器](../components/buzzer_service/buzzer_service.c)。

参考资料：[参考工程](E:/ESP-IDE/Project/projects/st7796-orientation/main/orientation_timer.c)、[最小亮屏工程](E:/ESP-IDE/Project/projects/st7796-screen-test/main/screen_test.c)、[屏幕资料](<E:/桌面/Wayne File/课程/嵌入式课设/数据手册/显示屏.pdf>)、[ESP-IDF SPI 文档](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32s3/api-reference/peripherals/spi_master.html)。
