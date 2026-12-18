# 用串口日志验证 LIS3DSH 翻面计时

更新：2026-12-18。

只接主控和 LIS3DSH 时，可以通过 `APP_CORE` 日志观察真实的姿态确认、任务切换和倒计时。日志读取原来的 `timer_model` 状态；传感器、事件总线、计时、显示请求、蜂鸣请求、统计和 BLE 仍使用原来的流程。

## 接线与运行

当前工程配置为 ESP32-S3 N8R8，LIS3DSH 的 SDA=GPIO5、SCL=GPIO4、INT1=GPIO6，I²C 地址为 0x1E。按当前实际接线核对，旧验证工程的引脚不能直接沿用。

在已配置的 ESP-IDF 终端中，从工程根目录重新构建并烧录：

```powershell
idf.py build
idf.py -p COMx flash monitor
```

把 `COMx` 替换为实际串口，日志波特率为 115200。本次增加的是源码日志，旧的预编译 BIN 不包含这些日志。

不用注释 `display_service_start()` 或替换 `app_core`。当前 LCD 驱动只发送 SPI 命令，不读回屏幕应答；没有接屏幕时，仍会正常发出显示请求。`screen=OFF` 表示软件要求熄屏，并不能代替屏幕实物的功耗测量。主控 Flash/PSRAM 型号检查和外设驱动错误检查仍然生效。

## 如何读日志

重点查看标签为 `APP_CORE` 的行。`SENSOR` 和 `ORIENT` 的采样诊断也继续保留。

业务动作发生时立即打印；另外每约 1 秒打印一行 `STATUS`，运行、暂停、等待、完成和故障状态都有输出。因此，暂停时可以直接观察剩余时间保持不变。

| 动作标记 | 含义 |
| --- | --- |
| `READY` | 业务任务就绪，等待计时面 |
| `POSE` | `app_core` 已接受一次新的稳定姿态确认 |
| `START` | 从该面的预设开始新任务，包括完成后重新启动 |
| `SWITCH` | 切到其他计时面，显示旧任务、旧剩余时间及新 side；旧的未完成任务不计入记录 |
| `PAUSE` | 暂停当前任务，保留剩余时间 |
| `RESUME` | 继续原任务的剩余时间 |
| `DISPLAY` | 屏幕开关状态变化，任务没有因此重新开始 |
| `STATUS` | 周期性打印当前业务快照 |
| `DONE` | 一轮自然完成，剩余时间为零，本次启动的完成次数增加一次 |
| `ALARM` | 完成提醒已进入蜂鸣队列；即使未接蜂鸣器也能看见请求 |
| `REARM` | 完成后的重开条件已解锁，接下来仍需确认计时面 |
| `FAULT` | 输入已终止，计时冻结 |

快照示例：

```text
APP_CORE: STATUS state=RUNNING side=0 task=Y+ confirmed=Z- remaining=01:48 screen=OFF restart=N/A completed=0
```

| 字段 | 含义 |
| --- | --- |
| `state` | `WAITING` 等待、`RUNNING` 运行、`PAUSED` 暂停、`DONE` 完成、`FAULT` 输入故障 |
| `side` | 任务编号 0～3；-1 表示没有选择任务 |
| `task` | 当前保留的计时任务所属方向；没有任务时为 UNKNOWN |
| `confirmed` | 最近一次被业务层接受的稳定方向；运动中保留最近的确认值，不能当作实时姿态 |
| `remaining` | 真实剩余时间，格式为 分:秒，和原显示快照一致 |
| `screen` | 原流程要求的屏幕状态 ON/OFF |
| `restart` | DONE 时 LOCKED=等待破坏稳定姿态，ARMED=允许在计时面重新放稳；其他状态为 N/A |
| `completed` | 本次开机以来自然完成的次数，不是 NVS 中的历史累计次数 |

上例表示：正在进行 Y+ 的任务，最近确认的姿态是 Z−，软件要求熄屏，但剩余时间仍在减少。翻到 Z 面不会把 `task` 改成 Z 面。

## 默认方向与操作步骤

以下使用当前默认映射；实际安装后的屏幕朝上/朝下仍需校准。启动时打印的 `Map side=...` 和屏幕方向绑定是运行配置的依据。

| 稳定方向 | side | 默认作用 | 确认时间 |
| --- | --- | --- | --- |
| Y+ | 0 | 2 分钟计时 | 约 1 秒 |
| X+ | 1 | 10 分钟计时 | 约 1 秒 |
| Y− | 2 | 15 分钟计时 | 约 1 秒 |
| X− | 3 | 20 分钟计时 | 约 1 秒 |
| Z+ | 保留原任务 | 屏幕朝上：暂停 | 约 350ms |
| Z− | 保留原任务 | 屏幕朝下：熄屏，原任务继续；原来暂停时恢复 | 约 350ms |

1. 上电后先稳定放在 Z+ 或 Z−，应为 `WAITING`，不会凭空创建任务。
2. 放稳 Y+ 约 1 秒，应出现 `POSE`、`START`，剩余时间从 `02:00` 开始逐步减少。
3. 翻到 Z+，应出现 `PAUSE`；继续等待数秒，`STATUS` 的剩余时间保持不变。
4. 翻到 Z−，应出现 `RESUME`，`screen=OFF`，剩余时间继续减少。
5. 从 Z− 翻至 Z+，中途经过的侧面保持不足 1 秒；最终应暂停原任务，期间不应出现 `SWITCH` 或新的 `START`。
6. 另外把 X+ 真正放稳 1 秒，应出现 `SWITCH`，然后 `START` 从 `10:00` 开始。旧任务未完成，不增加 `completed`。
7. 为了较快验证完成，可以再切回 Y+，等待默认的 2 分钟自然归零。应出现一次 `DONE` 和对应的 `ALARM`，之后 `STATUS` 保持 `DONE`、`00:00`、`restart=LOCKED`。
8. 继续保持姿态，不应自动出现下一次 `START`。随后明确离面/运动约 200ms，再把计时面放稳约 1 秒，才开始下一轮。运动已先解锁而尚未放稳时，可看到 `REARM`；若新的稳定面确认已经直接启动任务，则以新的 `START` 为准。

说明：1 秒要求的是持续静止，而非单纯方向标签保持不变。如果在翻转的中间侧面真实停稳超过确认时间，就会按正常规则切换。

以下只演示日志字段，时间取决于实际翻转操作，并非上板实测记录：

```text
APP_CORE: POSE confirmed=Y+ role=COUNTDOWN
APP_CORE: START state=RUNNING side=0 task=Y+ confirmed=Y+ remaining=02:00 screen=ON restart=N/A completed=0
APP_CORE: STATUS state=RUNNING side=0 task=Y+ confirmed=Y+ remaining=01:59 screen=ON restart=N/A completed=0
APP_CORE: POSE confirmed=Z+ role=PAUSE
APP_CORE: PAUSE state=PAUSED side=0 task=Y+ confirmed=Z+ remaining=01:59 screen=ON restart=N/A completed=0
APP_CORE: STATUS state=PAUSED side=0 task=Y+ confirmed=Z+ remaining=01:59 screen=ON restart=N/A completed=0
APP_CORE: POSE confirmed=Z- role=SCREEN_OFF
APP_CORE: RESUME state=RUNNING side=0 task=Y+ confirmed=Z- remaining=01:59 screen=OFF restart=N/A completed=0
APP_CORE: STATUS state=RUNNING side=0 task=Y+ confirmed=Z- remaining=01:58 screen=OFF restart=N/A completed=0
APP_CORE: POSE confirmed=X+ role=COUNTDOWN
APP_CORE: SWITCH old-side=0 old-task=Y+ old-remaining=01:58 -> side=1; unfinished session discarded without record.
APP_CORE: START state=RUNNING side=1 task=X+ confirmed=X+ remaining=10:00 screen=ON restart=N/A completed=0
```

## 日志实现与验证边界

日志实现在 `components/app_core/app_core.c`。`TIMER_STATUS_LOG_PERIOD_US` 控制周期快照间隔，默认 1000000 微秒；姿态心跳不会重复打印 `POSE`，蜂鸣队列重试也不会重复打印 `DONE`。日志不用于驱动倒计时，不新增业务事件或延时。

主机端完整链路测试会捕获这些消息，检查暂停后数十秒剩余时间不变、熄屏后继续减少、换面放弃未完成任务、完成仅记一次、DONE 不循环、解锁重开，以及蜂鸣队列重试时仍先看到完成日志。真实串口时序和传感器静止阈值需要上板验证。
