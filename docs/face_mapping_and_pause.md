# LIS3DSH 六方向、软件面与翻面暂停

更新：2026-12-15。工程：`Timer_learning`。本说明采用本次明确的临时交互规则：稳定选面自动启动，只保存完整完成的任务，不采用“按＋启动”和“中途换面也累计”的产品方案。

## 当前动作规则

| 输入或动作 | 结果 | 是否新增保存记录 |
| --- | --- | --- |
| 某计时面连续确认约 350ms | 自动从该面预设开始 | 否 |
| 晃动、倾斜、UNKNOWN、另一面未保持够 350ms | 保持原计时或暂停状态 | 否 |
| 稳定换到另一计时面 | 放弃旧任务未用时间，从新面完整预设开始 | 否 |
| 稳定进入屏幕向上或向下方向 | 冻结原任务的精确剩余时间，显示 PAUSE | 否 |
| 两个屏面之间稳定翻转 | 保持同一暂停会话，剩余时间不变 | 否 |
| 暂停后稳定回原计时面 | 自动继续原剩余时间 | 否 |
| 暂停后稳定进入另一计时面 | 放弃旧任务，启动新面完整预设 | 否 |
| 人工禁用暂停映射后，稳定进入未分配方向 | 放弃未完成任务，显示 WAIT / 0:00；默认配置没有此类方向 | 否 |
| 倒计时自然完成 | DONE，蜂鸣一次，累计预设时长和成功次数 | 是，一次 |
| 完成后原地晃动或重复原面报告 | 保持 DONE，不自动循环 | 否 |
| 完成后确认另一姿态，再回原计时面 | 启动新一轮完整倒计时 | 新一轮完成前不保存 |
| 输入终止故障 | 冻结并显示 FAULT，禁止继续或完成 | 否 |

暂停不是取消；屏幕向上和向下均保留原任务，两个屏面之间翻转也不会取消或续计。只有稳定换到另一计时面才放弃原任务并开始新预设。一次暂停/恢复后的任务只有最终自然归零才计入统计，暂停期间不计入该任务的运行时间。已有完成记录不受后续中断任务影响。

当前屏幕实际对应方向尚未确认，先沿用现有软件分面：`TIMER_SCREEN_UP_ORIENTATION` 默认 Z+，`TIMER_SCREEN_DOWN_ORIENTATION` 默认 Z−，两者均已启用暂停。这里的“上/下”标签是临时映射，不表示实物已经校准；两者业务动作相同，所以互换标签不影响当前暂停行为。若屏幕法线实际属于 X 或 Y 轴，需要连同四个计时方向一起重新分配。

## 软件“面”的完整对照表

以下是出厂代码配置，不是已经实测的外壳朝向。X+/X− 等描述传感器读数的主要分量及符号；“上/右/下/左”描述未旋转 UI 中的四个逻辑位置。

| LIS3DSH 方向 | 枚举值 | 大致稳定读数 mg（x,y,z） | 软件面 | side | 预设 | UI 顺时针旋转 | 稳定确认后的行为 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| X+ | `ORIENTATION_X_POS = 1` | (+1000,0,0) | 右 RIGHT | 1 | 10 分钟 | 90° | 新面启动；原面运行不重置 |
| X− | `ORIENTATION_X_NEG = 2` | (−1000,0,0) | 左 LEFT | 3 | 20 分钟 | 270° | 新面启动；原面运行不重置 |
| Y+ | `ORIENTATION_Y_POS = 3` | (0,+1000,0) | 上 TOP | 0 | 2 分钟 | 0° | 新面启动；原面运行不重置 |
| Y− | `ORIENTATION_Y_NEG = 4` | (0,−1000,0) | 下 BOTTOM | 2 | 15 分钟 | 180° | 新面启动；原面运行不重置 |
| Z+ | `ORIENTATION_Z_POS = 5` | (0,0,+1000) | 屏幕向上（软件暂定）PAUSE | 保留原会话面 | — | 保持原阅读方向 | 暂停，保留剩余时间 |
| Z− | `ORIENTATION_Z_NEG = 6` | (0,0,−1000) | 屏幕向下（软件暂定）PAUSE | 保留原会话面 | — | 保持原阅读方向 | 暂停，保留剩余时间 |
| 不确定 | `ORIENTATION_UNKNOWN = 0` | 过渡、斜放或运动等 | MOTION，不是第七个面 | — | — | 保持原界面方向 | 保持原会话，不取消也不续计 |

软件“下 BOTTOM”是 Y− 对应的计时面，不等于“屏幕朝下”；两者必须分别配置。

## 人为修改的位置

统一修改 `components/app_bus/include/timer_config.h`。方向、数字和业务共用同一份配置，不需要同时改计时核心、输入驱动和 UI。

```c
// 四个逻辑计时面对应的传感器方向
#define TIMER_TOP_ORIENTATION    ORIENTATION_Y_POS
#define TIMER_RIGHT_ORIENTATION  ORIENTATION_X_POS
#define TIMER_BOTTOM_ORIENTATION ORIENTATION_Y_NEG
#define TIMER_LEFT_ORIENTATION   ORIENTATION_X_NEG

// 两个屏面都暂停；安装后可调整方向
#define TIMER_SCREEN_UP_ORIENTATION   ORIENTATION_Z_POS
#define TIMER_SCREEN_DOWN_ORIENTATION ORIENTATION_Z_NEG

// 四边显示的分钟数，也用于实际倒计时与完整记录
#define TIMER_TOP_MINUTES    2u
#define TIMER_RIGHT_MINUTES  10u
#define TIMER_BOTTOM_MINUTES 15u
#define TIMER_LEFT_MINUTES   20u
```

修改头文件中现有宏的值，不要重复粘贴定义。分钟数当前允许 1～99，避免超出四边数字布局。四个计时方向必须有效且互不重复，两个有效暂停方向也必须不同，并且不能同时属于计时面；配置冲突会在启动服务前报错。`ORIENTATION_UNKNOWN` 可以禁用某一屏面绑定，被留空的方向会按未分配方向处理；当前默认没有禁用。

### 例 1：确认屏幕朝下是 Z−

默认配置就是：

```c
#define TIMER_SCREEN_UP_ORIENTATION   ORIENTATION_Z_POS
#define TIMER_SCREEN_DOWN_ORIENTATION ORIENTATION_Z_NEG
```

Z+ 和 Z− 均为 PAUSE。A 运行→任一 Z 面放稳会暂停，Z+↔Z− 保持原剩余时间；任一 Z 面→A 放稳会续计，任一 Z 面→B 放稳会放弃 A 并启动 B。

如果测出屏幕朝下是 Z+，同时交换两个宏：UP 改为 Z−，DOWN 改为 Z+。不能只把两个宏都设为 Z+。由于当前二者都暂停，交换只修正物理命名，不改变计时操作。

### 例 2：希望上边显示 5 分钟

```c
#define TIMER_TOP_MINUTES 5u
```

上边数字、实际计时和成功记录会一起变为 5 分钟。

### 例 3：计时面与实物装反

交换相应的方向宏。例如交换 TOP 和 BOTTOM 的 Y+/Y−，两面的预设和软件边缘位置仍由 TOP/BOTTOM 身份决定。若只是希望交换数字，则交换对应的 `*_MINUTES`；不要修改方向枚举的数值或传感器原始轴数据。

### 例 4：屏幕朝下实测为 X−

按实物确认其余四个侧面，下面是一组可用的软件示例：

```c
#define TIMER_TOP_ORIENTATION    ORIENTATION_Y_POS
#define TIMER_RIGHT_ORIENTATION  ORIENTATION_Z_POS
#define TIMER_BOTTOM_ORIENTATION ORIENTATION_Y_NEG
#define TIMER_LEFT_ORIENTATION   ORIENTATION_Z_NEG
#define TIMER_SCREEN_UP_ORIENTATION   ORIENTATION_X_POS
#define TIMER_SCREEN_DOWN_ORIENTATION ORIENTATION_X_NEG
```

此时 X+ 和 X− 均暂停，四个计时面用 Y+/Z+/Y−/Z−。界面的四边数字仍是 TOP=2、RIGHT=10、BOTTOM=15、LEFT=20，不会跟随枚举编号错误交换。

## 如何确定实际屏幕朝下方向

1. 接好现有 LIS3DSH，将串口监视器打开。
2. 将屏幕朝下放稳至少约 1 秒，读取 `ORIENT` 日志的 `stable` 和 `mg`。
3. 例如 `stable=Z-(6) mg=(小值,小值,约-1000)`，说明此安装下的屏幕朝下方向是 Z−。
4. 记录其余姿态并检查与四个计时面是否对应，再修改配置；不能仅根据 PCB 图片或传感器名称推断。
5. 重新编译、烧录后，启动日志会逐行打印 `Map side=... orientation=... preset=... rotation=...`，以及 `Screen-up=Z+ Screen-down=Z-; both pause`。`UNBOUND` 表示某一绑定被人工禁用。

稳定确认事件还会打印 `Confirmed ... role=COUNTDOWN/PAUSE/IDLE`，并打印 `Started`、`Paused`、`Resumed` 或放弃任务的日志。传感器瞬时值 `instant` 可以在晃动时变为 UNKNOWN，但确认值 `stable` 会保持上一次方向，这是防止晃动重置计时的设计。

## 修改稳定时间

`components/input_service/include/orientation.h` 中：

```c
#define ORIENTATION_CONFIRM_US 350000LL
```

单位是微秒，350000 表示 350ms。改变该值会同时影响启动、换面、暂停和恢复的确认时间；越短越容易误触发。50ms 采样间隔检查只重置待确认候选，不直接清掉原任务。输入数据中断达到故障条件则进入 FAULT，不作为普通晃动处理。

## 精度、保存与显示边界

- 暂停保存微秒级剩余值，恢复时重建截止时间，不把每次暂停前的向上取整秒数重新当作时长，因此反复暂停不会逐次增加一秒。
- 普通事件仍沿用现有核心顺序：先完成处理时刻已到期的旧任务，再处理新的确认姿态；终止输入故障优先冻结。
- 只有自然完成会增加完成次数并通知 `focus_stats` 保存。未完成的换面、暂停、非计时面和故障不会增加统计，也不会建立新的未完成记录。
- 本次两个屏面均只执行软件暂停并显示 PAUSE，不区分亮屏暂停和关屏暂停；不添加触摸启动，不控制屏幕供电/背光，也不承诺休眠功耗。物理屏幕朝向和背光接线确认后再接入硬件关屏。
- 当前未完成会话仍不跨重启恢复；已保存的完整记录保留。`dist/ble_20261214/` 是上一版本交付物，不会随源码变化自动更新。

## 软件回归

`tests/host/run_tests.ps1` 包含默认 Z+/Z− 均暂停、上/下标签交换、自定义 X+/X− 均暂停与四个计时面重新映射、人工禁用两屏面绑定，以及方向重复/与计时面冲突/预设越界拒绝测试。

```powershell
# 在 Visual Studio 开发者 PowerShell 运行
.\tests\host\run_tests.ps1 -Compiler cl
```

覆盖晃动保持、非计时面取消、微秒级暂停/继续、暂停后换面、完成去重、传感器故障、四方向 PAUSE 显示以及完整任务到 BLE 回执的主机链路。测试使用主机替身，不产生真实 I²C/SPI/GPIO 或手机无线通信。

2026-12-15 最新验证结果：主机回归全部通过，覆盖默认两屏面暂停、上/下标签交换、X+/X− 重新映射、两暂停面之间保持精确剩余时间及完整任务到 BLE 回执的链路。自定义双暂停映射的 GCC/Picolibc 配置下，全部 19 个项目 C 源文件通过 ESP32-S3 目标检查。ESP-IDF 6.1.1 / ESP-Clang 21.1.3 完整编译、链接、镜像生成和分区检查通过。最新固件为 `build/ble-clang/Timer_learning.bin`，704064 字节，默认 Z+、Z− 均暂停，应用分区剩余约 33%。未连接硬件或烧录。

最新日志位于 `build/dual-screen-pause-check/host-tests.log`、`firmware-build.log`、`target-custom-screen-axes.log` 和 `validation-summary.json`；旧的 `build/flip-pause-check/` 记录仅对应上一版单暂停方向逻辑。
