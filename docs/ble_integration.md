# BLE 集成与整链路软件联调

更新日期：2026-12-14。目标工作区：`E:\ESP-IDE\Project\Timer_learning`。
蓝牙来源：`E:\ESP-IDE\Project\FocusTimerBleEsp32\FocusTimerBleEsp32`，保留来源工程及 APK。

2026-12-15 补充：六方向分配与暂停行为见 [软件面与翻面暂停](face_mapping_and_pause.md)。统计口径仍是仅保存完整完成的任务；下表中的普通晃动不包含已经稳定确认的非计时面。

2026-12-16 硬件更新：主控明确为 ESP32-S3-DEV-KIT-N8R8-M，接线和内存以 [硬件适配修改日志](硬件适配修改日志_2026-12-16.md) 为准。协议和 NVS 格式保持一致，旧构建记录及 dist 归档只对应当时版本。

## 当前功能

当前计时面需要静止约 1 秒，屏幕朝上/朝下约 350ms 确认，四个预设为 2/10/15/20 分钟。朝上暂停、朝下熄屏继续计时；完成后必须出现有效运动并重新放稳才重开，不自动循环。当前蜂鸣 GPIO 为 15，统计、NVS 和 BLE 使用原有协议，手机端为来源工程的 `FocusTimerSync-v0.3-debug.apk`。

| 动作 | 计时器 | 手机统计 |
| --- | --- | --- |
| 首次选中计时面 | 按该面预设开始 | 不立即增加 |
| 普通晃动、重复同面 | 继续当前任务 | 不增加 |
| 屏幕朝上（当前 Z+） | 暂停并保留剩余时间 | 不增加 |
| 屏幕朝下（当前 Z−） | 熄屏并继续原任务，原来暂停则恢复 | 完整完成后保存，熄屏不阻止同步 |
| 人工禁用暂停后留下的未分配面 | 放弃未完成任务并等待；默认配置没有此类面 | 不增加 |
| 提前换到另一计时面 | 按新面预设重新开始 | 未完成的旧任务不计入 |
| 自然完成 2 分钟 | DONE，蜂鸣一次 | 累计时长 +120 秒，次数 +1 |
| 完成后保持原面 | 停留 DONE，不循环 | 不增加 |
| 完成后明确运动约 200ms，再在计时面静止 1 秒 | 开始下一轮，旧运动标记不能重复解锁 | 新一轮完成前不增加 |
| 再完成 10 分钟 | DONE，蜂鸣一次 | 累计为 720 秒、2 次，即 12 分钟、2 次 |
| 手机未连接 | 继续计时、显示、蜂鸣和保存 | 重新连接后获取累计快照 |
| 输入终止故障 | 冻结并显示 FAULT | 不把故障中止的任务计为完成；已有完成记录仍可同步 |
| 重启 | 当前未完成倒计时不恢复 | 已成功保存的累计统计恢复 |

统计口径是“自然完成的任务”，不包含未完成的运行秒数。蓝牙断开、ACK 重试、重复读取、蜂鸣队列重试都不增加次数。这个版本没有新增手机远程启停或修改预设指令。

## 模块连接

| 模块 | 输入与输出 | 任务边界 |
| --- | --- | --- |
| input_service | I²C/INT1 → 方向事件 → app_bus | 采样与确认逻辑沿用原工程 |
| app_core/timer_model | 方向事件 → 倒计时、完成计数、完成秒数 | 单调时钟推进；完成转换只累计一次 |
| app_core/app_core | 模型 → 显示快照、蜂鸣请求、累计统计邮箱 | 蓝牙状态通过线程安全快照读取，不等待手机 |
| display_service | app_view → ST7796 绘图 | 原有 SPI 独占与旋转刷新 |
| buzzer_service | 一次请求 → GPIO15 LOW 150ms → HIGH | 独立任务 |
| focus_stats | 本次开机累计值 → NVS 提交 → 可同步快照 | 长度 1 邮箱覆盖为最新累计值；独立任务写 Flash |
| ble_service | 已提交快照 → GATT 指示 → 手机 ACK → 确认读取 | NimBLE 回调及定时器均在 BLE host 队列 |

`timer_model` 的 `completed_seconds/completed_count` 是本次开机累计值，与蜂鸣请求是否入队分别维护。`focus_stats` 以开机时读到的记录为基数，加上最新开机累计值。因此邮箱覆盖多个完成通知仍能保留完整总数，不依赖逐条增量事件。

NVS 使用 `focus_stats/record_v1`，保存与手机相同的 24 字节记录。BLE 只能取到 `nvs_commit` 成功后的记录。写入失败会保留旧快照并约 1 秒后重试；本地倒计时不等待写入。极短时间内在完成和提交之间断电，最新尚未提交的记录可能丢失，可通过 `FOCUS_STATS: Committed ...` 日志判断保存完成。

累计记录缺失时初始化新记录；记录损坏、身份不匹配或 NVS 初始化失败时记录错误，不自动擦除整片 NVS。统计/BLE 初始化失败后，本地计时链路仍启动。

## 与手机 0.3 的协议

设备名仍为 `FocusTimer-ESP32`。UUID、字节顺序和读写权限沿用来源工程。

| 用途 | UUID | 权限/长度 |
| --- | --- | --- |
| 主服务 | `f0311000-4d71-434a-a219-ec9eac035abb` | Service |
| 快照读取 | `f0311001-4d71-434a-a219-ec9eac035abb` | Read，24 字节 |
| 手机回执 | `f0311002-4d71-434a-a219-ec9eac035abb` | Write，12 字节 |
| 设备确认 | `f0311003-4d71-434a-a219-ec9eac035abb` | Read，12 字节 |
| 主动同步 | `f0311004-4d71-434a-a219-ec9eac035abb` | Indicate，先 12 字节、再 24 字节 |

| 字节偏移 | 长度 | 字段 |
| --- | --- | --- |
| 0 | 4 | device_id：芯片 MAC 的 FNV-1a 派生值，与旧工程一致 |
| 4 | 4 | epoch：统计周期 |
| 8 | 4 | revision：记录版本，每完成一次任务增加 1 |
| 12 | 8 | completed_seconds：累计完成秒数 |
| 20 | 4 | completed_count：累计完成次数 |

全部字段为无符号小端整数；12 字节身份为前 3 个字段。新记录初始版本为 1、总量为 0。版本号不再随每次发送或每 10 秒定时递增。

首次从旧演示固件升级时，读取原 `focus_demo/epoch`，将新统计周期设为旧值 +1；旧模拟分钟数不迁入真实记录。之后重启保持此周期、累计值和版本，避免把已有历史作为另一周期重复导入手机。若此前擦除过 NVS，或刷回高周期的旧演示版本，手机可能保留更高旧周期；此时应先确认手机上的测试数据再处理，固件不会擅自清除它。

主动同步条件是手机订阅 Indicate 且 ATT MTU ≥27。就绪后约 100ms 尝试首次同步；随后每秒检查一次已保存记录，新版本约 1 秒内发起；无新记录时约每 10 秒发送同版本快照。手机手动读取快照也可进入读快照 → ACK → 确认流程。

一次主动同步顺序：12 字节身份指示 → 链路确认 → 24 字节快照指示 → 手机入库并写同身份 ACK → 手机读同身份确认。整个交换冻结同一份快照，新完成任务留待下一轮。错误长度、身份不匹配或请求阶段过早到来的 ACK 被拒绝，同一轮重复 ACK/确认可重试。

15 秒未完成或指示发送失败时结束旧连接，再恢复广播；旧连接未结束前不开启另一轮。断线清理协议阶段，不清零累计统计。

## 蓝牙图标

| 颜色 | 状态 |
| --- | --- |
| 暗灰 | BLE 尚未启动或不可用 |
| 灰色 | 正在广播，尚未连接 |
| 蓝色 | 已连接，尚未同时满足订阅和 MTU 条件 |
| 青色 | 手机已就绪或正在同步 |
| 绿色 | 手机 ACK 后已经读取设备确认 |
| 红色 | BLE 初始化、广播或 host 错误 |

图标保持原有四方向旋转。电池图标仍是占位轮廓，未接入电量测量。

## 软件回归入口

在已有 GCC 终端运行：

```powershell
.\tests\host\run_tests.ps1
```

或在 Visual Studio 开发者 PowerShell 中运行：

```powershell
.\tests\host\run_tests.ps1 -Compiler cl
```

| 测试组 | 覆盖内容 |
| --- | --- |
| 输入与新交互回归 | 侧面 1 秒 / 屏面 350ms、三轴静止检查、运动标记、事件 FIFO、I²C/无数据/投递故障；最新记录在 `build/pose-rearm-check/` |
| 计时模型 6 项 | 四面预设、独立倒计时、同面去重、蜂鸣重试、完成统计、故障优先 |
| UI 4 个方向 | 像素旋转、侧边字形、局部计时更新、故障与蓝牙状态刷新 |
| BLE 协议 4 组 | 精确字节布局、64 位秒数、交换冻结、ACK 校验、重连、手动读、溢出 |
| 保存 5 个场景 | 初次启动、已有记录恢复、旧演示迁移、提交失败重试、损坏记录 |
| 业务整链路模拟 | 使用真实输入滤波、app_bus 和 app_core；模拟显示/蜂鸣请求出口与手机回执，验证两个任务共 720 秒、2 次 |

保存测试运行真实 `focus_stats.c` 工作任务，NVS 和 FreeRTOS 调度使用主机替身；整链路测试运行真实 `app_core.c`，不产生真实 I²C、SPI、GPIO 或无线通信。

## 本次实际验证结果

2026-12-14 已执行上述主机回归并全部通过，编译器为 MSVC C11，启用警告视为错误。补充的旧版本 ACK 拒绝断言也已通过。

ESP-Clang 21.1.3 完整构建通过，包含 ESP-IDF、NimBLE、全部业务组件、bootloader、分区表、ELF 链接、BIN 生成与分区大小检查。新固件在 `build/ble-clang/Timer_learning.bin`，大小为 702080 字节（约 686KiB）；应用分区 1MiB，剩余约 33%。

正常工程继续使用原 GCC/Picolibc 配置；BLE 选项已写入 `sdkconfig` 和 `sdkconfig.defaults`。本机 GCC 进程存在 Windows `Illegal System DLL Relocation` 启动错误，标准 GCC 构建在编译器探测阶段中止。另用真实 ESP32-S3/ESP-IDF/NimBLE 头文件及 GCC/Picolibc 配置检查了全部 19 个项目 C 源文件，均通过。

ESP-Clang 构建使用隔离的 `build/ble-clang/sdkconfig`（Newlib），未把正常工程改成 Clang。ESP-IDF 将 Clang 标为实验性工具链，因此此产物是待上板验证的集成固件，不能代替真实硬件与手机验收。

交付目录 `dist/ble_20261214/` 包含完整烧录所需的 app/bootloader/分区表、相对路径 `flash_args`、构建配置、来源 APK 和构建证据。根 `build/Timer_learning.bin` 是原有旧产物，不作为本次版本交付。

如需复现本机替代构建，在 ESP-IDF 终端确保 ESP-Clang 可执行程序已在 PATH，然后执行：

```powershell
New-Item -ItemType Directory -Path build/ble-clang/tmp -Force | Out-Null
Copy-Item dist/ble_20261214/firmware/sdkconfig.clang build/ble-clang/sdkconfig
$env:IDF_TOOLCHAIN = 'clang'
$env:TEMP = (Resolve-Path build/ble-clang/tmp).Path
$env:TMP = $env:TEMP
$env:TMPDIR = $env:TEMP
idf.py -B build/ble-clang -D SDKCONFIG=E:/ESP-IDE/Project/Timer_learning/build/ble-clang/sdkconfig build
```

若移动工程，替换 `SDKCONFIG` 为新路径。标准 GCC 构建使用新的 ESP-IDF 终端即可，或先清除本终端临时设置的 `IDF_TOOLCHAIN` 环境变量。

## 后续上板与手机验收

当前用户确认设备暂不在线，本次不进行烧录或真实无线/声音验收。

在已正确配置的 ESP-IDF 6.1.1 终端执行：

```powershell
Set-Location 'E:\ESP-IDE\Project\Timer_learning'
idf.py build
idf.py -p COM4 flash monitor
```

将 COM4 替换为开发板 CH343 的实测串口。2026-12-16 后使用 SDA5、SCL4、INT1=6；LCD 信号 GPIO10～14、电源使能 GPIO8、背光 PWM GPIO9；蜂鸣器 GPIO15。主控为 ESP32-S3-DEV-KIT-N8R8-M。

1. 开机平放：中央 WAIT，四边 2/10/15/20，串口显示 `FOCUS_STATS: Loaded ...` 与 `Advertising as FocusTimer-ESP32`。
2. 手机安装来源工程的 App 0.3，开启蓝牙和附近设备权限，扫描并连接 `FocusTimer-ESP32`。看到 `Phone connected`、`Phone ready`，图标变蓝再变青。
3. 等待首次同步：应依次看到 `Sync request sent`、`Snapshot sent`、`Phone ACK received`、`Confirmation read by phone`，图标变绿。新设备显示 0 分钟、0 次；已有记录显示恢复后的值，空等 10 秒不再凭空增加。
4. 稳定选择 2 分钟面，验证轻晃与短暂经过另一面仍连续倒计时；自然到时应 DONE 并只响一次。日志出现 `Committed ... seconds=120 count=1`，随后手机显示新增 2 分钟、1 次。
5. 重复停在同一面、平放和轻晃，计数不增加；提前换面重新计时，未完成的旧任务不增加次数。
6. 断开手机再完成任务：显示和蜂鸣继续工作；重新连接后同步最新累计值，不按蓝牙同步轮数累计。
7. 在 `Committed` 后重启：恢复相同 epoch 和累计值；重连同步不重复增加已导入记录。
8. 如需观察超时，使用 BLE 调试客户端订阅指示但不写 ACK，约 15 秒后应断开并恢复广播，本地倒计时继续。

串口日志中 `Committed` 验证设备保存，手机显示正确增量并出现最终确认日志验证整次无线同步。以上硬件步骤均待设备在线后执行。
