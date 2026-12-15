# 翻面计时器学习工程

GitHub 仓库：[Yaonff/FocusTimer](https://github.com/Yaonff/FocusTimer)。仓库根目录就是本 ESP-IDF 工程，可克隆后直接在根目录构建。源码、文档、测试及 `dist/ble_20261214/` 交付文件一并保存，`build/` 和本机编辑器配置由 `.gitignore` 排除。

当前版本（2026-12-15）采用稳定选面自动计时：晃动不打断；稳定换到另一计时面会放弃未完成任务，并启动新面的预设；只保存自然完成的完整记录。屏幕向上、向下均暂停，回原计时面自动续计；两个屏面之间翻转保持暂停和原剩余时间。

**六方向与软件面表、暂停配置和人工修改示例见 [LIS3DSH 六方向、软件面与翻面暂停](docs/face_mapping_and_pause.md)。** 当前沿用四个 X/Y 计时面的分配，将 Z+、Z− 均设为软件暂停面，暂标为屏幕向上/向下，实际安装方向仍待校准。界面上的“下 BOTTOM”与物理屏幕朝下是两个不同概念。

详细说明见 [翻面计时整合与判断逻辑](docs/flip_timer_integration.md)，其中包含判断阈值、模块职责、UI 布局和上板验收步骤。

本次新增部分见 [BLE 集成、协议与联调说明](docs/ble_integration.md)，包含统计口径、掉电恢复、手机验收步骤和验证边界。

- 输入：LIS3DSH → 六方向分类 → 350ms 新方向确认 → 事件总线。
- 业务：app_core/timer_model.c 维护选中侧面、唯一截止时间和完成提醒锁。
- 显示：display_service/timer_ui.c 绘制四边预设、计时数字、状态及旋转图标；lcd_panel 独占 SPI。
- 输出：完成时请求 buzzer_service，通过当前 GPIO7 低电平触发 MH-FMD 约 150ms。
- 统计：focus_stats 异步保存累计值；断开手机仍可计时和累计，重新连接后补同步。
- 蓝牙：ble_service 保留原 UUID 和 24 字节协议，使用实际累计值；蓝牙图标显示真实连接/同步状态。

预设对应关系：上 Y+ = 2 分钟、右 X+ = 10 分钟、下 Y− = 15 分钟、左 X− = 20 分钟。映射暂沿用参考工程，安装方向变化时在 components/app_bus/include/timer_config.h 调整。

在已配置的 ESP-IDF 6.1.1 终端执行：

```powershell
idf.py build
idf.py -p COM4 flash monitor
```

将 COM4 换成实际串口。本次按用户要求只做软件集成与验证，没有连接硬件或烧录。build 根目录中原有的固件不能当作本次集成版使用，构建结果以 BLE 集成说明为准。

主机回归入口：tests/host/run_tests.ps1。默认使用 GCC；也支持在 Visual Studio 开发者终端通过 -Compiler cl 使用 MSVC。测试不连接硬件。

此前 docs 中的“连续保持 5 秒”示例、手动＋启动方案及旧的平放保持规则属于历史阶段；当前行为以本说明及 face_mapping_and_pause.md 为准。`dist/ble_20261214/` 为 12 月 14 日的历史交付，当前源码重新构建后的产物位于相应 build 目录。
