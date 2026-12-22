#pragma once
#include "esp_err.h"

esp_err_t buzzer_service_start(void);
/* Nonblocking request: PCB v2 BUZZ_EN high for ~150ms, then low again. */
esp_err_t buzzer_service_beep_once(void);
