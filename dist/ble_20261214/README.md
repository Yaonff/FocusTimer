# BLE 集成版交付

日期：2026-12-14。已完成软件联调，真实硬件与手机验收待设备在线后执行。

- firmware/：ESP-Clang 21.1.3 / ESP-IDF 6.1.1 / ESP32-S3 构建产物及独立 sdkconfig.clang。
- mobile/：原 BLE 工程提供的 FocusTimerSync Android 0.3 APK，未修改。
- verification/：软件验证结果、目标检查及完整构建日志。
- SHA256SUMS.txt：本目录文件校验值。

正常源码配置继续使用 GCC/Picolibc。本目录固件使用 ESP-IDF 标记为实验性的 Clang 工具链和 Newlib，尚未做硬件验收。

连接硬件后，优先在正常 ESP-IDF 终端从工程根目录执行 idf.py build，再使用实际端口烧录。
如需烧录本目录中已经构建的集成固件，手动进入 firmware/，确认端口后执行：

```powershell
python -m esptool --chip esp32s3 --port COM4 -b 460800 --before default-reset --after hard-reset write-flash "@flash_args"
```

将 COM4 替换为实际端口。此命令写入 bootloader、分区表和应用，不执行整片擦除。NVS 中的已保存记录应保留。
完整业务规则、UUID、预期日志及上板步骤见工程 docs/ble_integration.md。
