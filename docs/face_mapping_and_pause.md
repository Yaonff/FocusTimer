# LIS3DSH 六方向、软件面与翻面计时

更新：2026-12-16。工程：`Timer_learning`，分支：`feature/flip-timer-dual-pause`。本文采用本次确认的交互规则，替代此前“两个屏面均暂停”的版本。

主控与 GPIO 见 [硬件适配修改日志](硬件适配修改日志_2026-12-16.md)。实际屏幕法向仍需装配后校准；下表 Z 正负只是软件默认映射。

## 当前动作规则

| 输入或动作 | 行为 | 是否新增完整记录 |
| --- | --- | --- |
| 计时面连续静止约 1 秒 | 按该面预设开始 | 否 |
| 运行中晃动、过渡姿态、短暂经过其他面 | 保持原任务与截止时间 | 否 |
| 另一计时面连续静止约 1 秒 | 放弃原未完成任务，从新面的完整预设开始 | 否 |
| 屏幕朝上静止约 350ms | 暂停，保留微秒级剩余时间，显示 PAUSE | 否 |
| 屏幕朝下静止约 350ms | 关闭背光、停止刷新，原任务继续；原任务暂停时恢复运行 | 否 |
| 从朝下翻向朝上，经过侧面不足 1 秒 | 保留原任务，最终朝上时暂停 | 否 |
| 原任务暂停后放稳原计时面约 1 秒 | 恢复原剩余时间 | 否 |
| 无任务时屏幕朝上或朝下 | 等待；朝下同时熄屏，不凭空创建任务 | 否 |
| 运行任务自然归零（包括熄屏期间） | DONE，蜂鸣一次，累计本轮开始时的完整时长与次数 | 是，一次 |
| 完成后持续保持原面、重复稳定报告 | 保持 DONE，不自动循环 | 否 |
| 完成后短暂抖动，或 I²C 错误/采样空档 | 不解锁同面重开 | 否 |
| 完成后明确打破姿态约 200ms，再在原计时面静止 1 秒 | 按该面预设开始下一轮；不要求先把另一个面放稳 | 新一轮完成前不保存 |
| 完成后确认另一姿态，再放稳计时面 | 开始新一轮完整计时 | 新一轮完成前不保存 |
| 输入终止故障 | 冻结，恢复亮屏显示 FAULT；不增加完成记录 | 否 |

运行中的晃动与完成后的重新启动使用不同业务规则。运行中即使产生运动标记，也不重置倒计时；完成后只有从本轮完成时刻开始或之后的有效运动才能解锁，旧运动标记不会在后续轮次重复使用。完成之前已经开始、跨越归零时刻的运动不会自动解锁同面重开。

屏幕朝上负责暂停，朝下负责屏幕低功耗并继续计时。朝上再翻至朝下会恢复原任务；新计时侧面的确认才会放弃旧任务。每次放弃未完成任务都不保存部分时长。

## 软件“面”的完整对照表

“上/右/下/左”表示未旋转 UI 中四个逻辑位置，不是已经实测的外壳朝向。

| LIS3DSH 方向 | 枚举 | 大致稳定读数 mg（x,y,z） | 软件面 | side | 预设 | UI 顺时针旋转 | 确认后的行为 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| X+ | `ORIENTATION_X_POS = 1` | (+1000,0,0) | RIGHT | 1 | 10 分钟 | 90° | 新任务开始；原任务运行中不重置 |
| X− | `ORIENTATION_X_NEG = 2` | (−1000,0,0) | LEFT | 3 | 20 分钟 | 270° | 新任务开始；原任务运行中不重置 |
| Y+ | `ORIENTATION_Y_POS = 3` | (0,+1000,0) | TOP | 0 | 2 分钟 | 0° | 新任务开始；原任务运行中不重置 |
| Y− | `ORIENTATION_Y_NEG = 4` | (0,−1000,0) | BOTTOM | 2 | 15 分钟 | 180° | 新任务开始；原任务运行中不重置 |
| Z+ | `ORIENTATION_Z_POS = 5` | (0,0,+1000) | 屏幕朝上（暂定） | 保留原任务面 | — | 保持原方向 | 暂停，亮屏 |
| Z− | `ORIENTATION_Z_NEG = 6` | (0,0,−1000) | 屏幕朝下（暂定） | 保留原任务面 | — | 保持原方向 | 原任务继续，熄屏 |
| 不确定 | `ORIENTATION_UNKNOWN = 0` | 过渡或运动中 | MOTION，不是第七面 | — | — | 保持原方向 | 不切换任务 |

软件 BOTTOM 与物理屏幕朝下必须分别配置。现在两个屏面的行为不同，互换 Z 正负标签会改变实际暂停/熄屏行为，装配后必须核对。

## 人为调整方向、数字和时间

修改 `components/app_bus/include/timer_config.h` 中既有宏的值：

```c
#define TIMER_TOP_ORIENTATION    ORIENTATION_Y_POS
#define TIMER_RIGHT_ORIENTATION  ORIENTATION_X_POS
#define TIMER_BOTTOM_ORIENTATION ORIENTATION_Y_NEG
#define TIMER_LEFT_ORIENTATION   ORIENTATION_X_NEG

#define TIMER_SCREEN_UP_ORIENTATION   ORIENTATION_Z_POS
#define TIMER_SCREEN_DOWN_ORIENTATION ORIENTATION_Z_NEG

#define TIMER_TOP_MINUTES    2u
#define TIMER_RIGHT_MINUTES  10u
#define TIMER_BOTTOM_MINUTES 15u
#define TIMER_LEFT_MINUTES   20u
```

四个计时方向必须有效且互不重复，不能与屏面绑定重叠；预设范围为 1～99 分钟。预设同时用于显示、实际倒计时和完整记录。将某个屏面宏设成 `ORIENTATION_UNKNOWN` 可禁用其绑定，留下的未分配方向沿用 WAIT/放弃未完成任务规则。

例如屏幕朝下实测为 X−，可按实物重新分配：

```c
#define TIMER_TOP_ORIENTATION    ORIENTATION_Y_POS
#define TIMER_RIGHT_ORIENTATION  ORIENTATION_Z_POS
#define TIMER_BOTTOM_ORIENTATION ORIENTATION_Y_NEG
#define TIMER_LEFT_ORIENTATION   ORIENTATION_Z_NEG
#define TIMER_SCREEN_UP_ORIENTATION   ORIENTATION_X_POS
#define TIMER_SCREEN_DOWN_ORIENTATION ORIENTATION_X_NEG
```

此时 X+ 暂停，X− 熄屏运行；四个计时面为 Y+/Z+/Y−/Z−。方向宏需要修改原定义，不要在文件尾重复添加。界面数字仍由 TOP/RIGHT/BOTTOM/LEFT 的预设决定。

稳定及运动阈值在 `components/input_service/include/orientation.h`：

```c
#define ORIENTATION_CONFIRM_US        1000000LL // 计时侧面：1 秒
#define ORIENTATION_SCREEN_CONFIRM_US  350000LL // 两个屏面：350ms
#define ORIENTATION_BREAK_CONFIRM_US   200000LL // 完成后明显离面/运动：200ms
#define ORIENTATION_MAX_SAMPLE_GAP_US   50000LL // 候选期间允许的采样间隔
#define ORIENTATION_STILL_DELTA_MG             60
#define ORIENTATION_BREAK_DELTA_MG            200
```

确认时间从候选静止开始累计，1 秒包含完整确认过程，不是在原 350ms 后再加 1 秒。候选需要接近该面法向，整个确认窗口三轴相对锚点的变化均不超过 60mg；继续转动就重置候选。完成后的运动解锁要求相对已确认姿态出现明显偏离或离面，并连续保持约 200ms。I²C 错误和超过 50ms 的数据间隔只令候选失效，不生成运动标记。

这些数值是软件初值，需上板调试验证。阈值只能降低误触，无法从相同动作中绝对区分“路过”和“想换面”。

## 确认真实屏幕法向

1. 打开串口监视器，将屏幕朝下放稳至少 1 秒。
2. 查看 `ORIENT` 中 `settled=1`、`stable` 及 `mg`；例如 `stable=Z-(6)` 且 z 约 −1000mg，才说明该装配下朝下对应 Z−。
3. 依次记录六个实物面，再修改上述方向宏；不能仅由 PCB 接线图推断安装朝向。
4. 启动日志会打印四个 `Map side=...`，以及朝上暂停、朝下熄屏运行的绑定；`UNBOUND` 表示某屏面未绑定。

输入服务内部保留最后确认面用于日志，但业务拿到的是“当前已放稳的面”。候选期间使用 UNKNOWN；它保留原任务，而不是创建一个新面。确认时间标识会在同面重新放稳后变化，运动标记则保证 DONE 不会仅因重确认或采样空档重开。

## 屏幕低功耗边界

当前实现为 GPIO9 背光 PWM 置零并停止 UI 像素/SPI 刷新，GPIO8 的 LCD 逻辑电源保持开启。显示任务持续接收最新快照，唤醒时先完整重绘最新状态，再开启背光。这样不会暂停计时、记录、蜂鸣或 BLE，也不需要每次唤醒重做整套屏幕上电初始化。

这是屏幕侧的低功耗控制，不是 ESP32 深度睡眠，也不是整机功耗测量结论。DONE 可以在熄屏期间发生并正常记录；传感器终止故障会恢复亮屏提示。

## 编辑流程约定

已确认的产品规则是：进入编辑放弃当前未完成任务；修改四面数字；退出编辑后重新确认姿态，计时面按最新预设从头开始，即使没有修改数字也如此。返回工作时朝上亮屏等待、朝下熄屏等待。

本次先实现姿态、计时、完成重开和屏幕行为。模式按键、触摸加减、动态预设存储与编辑 UI 尚未接入；上述编辑规则是后续入口的约定，当前代码的预设仍通过头文件设置。

## 保存、精度与验证

暂停保存微秒级剩余值，恢复时重建截止时间，避免每次暂停增加一秒。只在自然完成转换时增加一次统计；完成提示入队重试、稳定心跳、运动解锁和新一轮开始都不增加记录。核心先结算已经到期的旧任务，再处理新姿态；输入终止故障优先冻结。

主机回归入口：

```powershell
# Visual Studio 开发者 PowerShell
.\tests\host\run_tests.ps1 -Compiler cl
```

覆盖默认映射、上/下互换、X 轴屏面、自定义计时方向及禁用屏面；包含不循环、100ms 抖动/数据空档不解锁、完成后 200ms 运动加 1 秒同面重开、跨越归零的旧运动不解锁、朝下经中间面到朝上、熄屏归零、唤醒先重绘，以及完整记录到 BLE ACK 的软件链路。

本次日志位于 `build/pose-rearm-check/`，完整固件位于 `build/pose-rearm-clang/Timer_learning.bin`。旧的 `build/dual-screen-pause-check/` 与 `build/hardware-migration/` 保留对应旧版本记录；`dist/ble_20261214/` 仍是历史归档。没有连接硬件或烧录。

本次软件验证全部通过：主机回归输出 84 条 PASS（含多映射测试），GCC/Picolibc 配置下全部 20 个项目 C 源文件通过 ESP32-S3 类型/API 检查；ESP-IDF 6.1.1 / ESP-Clang 21.1.3 完整编译、链接、镜像及分区尺寸检查通过。应用镜像 730512 字节，1MB 应用分区剩余约 30%，分区布局与硬件适配版本一致。

镜像 SHA-256：`541f620c36bbd29489b2eccdefb0dfbf3e92b7567b464816ef538f2dfd07633b`。结果汇总为 `build/pose-rearm-check/validation-summary.json`，主机、目标配置和完整构建日志分别为 `host-tests.log`、`target-gcc-config.log`、`firmware-build.log`。完整构建使用独立 Clang 配置，未将根目录配置改成 Clang，也未执行 GCC 链接验证。
