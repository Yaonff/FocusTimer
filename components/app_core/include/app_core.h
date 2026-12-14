#pragma once

#include "esp_err.h"
/* 先初始化 app_bus，再启动业务任务。 */
esp_err_t app_core_start(void);
