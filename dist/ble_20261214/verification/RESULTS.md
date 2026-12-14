# 软件验证记录：2026-12-14

- MSVC C11 /W3 /WX：输入 13 项、计时模型 6 项、UI 四方向、BLE 协议 4 组、持久化 5 场景、真实 app_core 整链路模拟全部通过。
- 修改旧版本 ACK 断言后，BLE 协议 4 组已重新编译执行通过。
- ESP-Clang + ESP32-S3 真实 ESP-IDF/NimBLE 头文件：全部 19 个项目 C 源文件通过（GCC/Picolibc 配置，-Wall -Wextra -Werror）。详见 target-check.log。
- ESP-Clang 21.1.3 + ESP-IDF 6.1.1：完整固件构建、ELF 链接、BIN 生成与分区检查通过；应用 BIN 702080 字节，应用分区 1048576 字节，剩余 33%。详见 clang-build.log。
- 链接映射：DIRAM 静态使用 212427/341760 字节，剩余 129333 字节；该数值不是 BLE 启动后的可用堆实测。
- 标准 GCC 受本机 Windows Illegal System DLL Relocation 阻断，错误发生在编译器探测阶段。保留工程原 GCC/Picolibc 配置及全部既有已启用非 BLE 配置值，新增 NimBLE 配置；替代 Clang 构建使用单独 Newlib 配置。
- 用户确认设备暂不在线，本次未烧录、未执行真实 I²C/SPI/GPIO/蜂鸣/手机无线验收。

主机测试中的 NVS、任务调度、显示/蜂鸣出口和手机传输存在模拟边界。实际使用前按 docs/ble_integration.md 完成上板验收。
