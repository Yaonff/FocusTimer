#pragma once

#include "esp_err.h"
#include "driver/i2c_master.h"
esp_err_t board_i2c_init(void);

/* 初始化成功后使用；设备驱动通过此句柄访问总线。 */
i2c_master_bus_handle_t board_i2c_get_bus(void);
