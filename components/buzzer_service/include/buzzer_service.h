#pragma once
#include "esp_err.h"

esp_err_t buzzer_service_start(void);
/* Nonblocking request: GPIO low for approximately 150ms, then high again. */
esp_err_t buzzer_service_beep_once(void);
