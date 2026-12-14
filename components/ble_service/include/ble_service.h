#pragma once
#include "app_view.h"
#include "esp_err.h"

esp_err_t ble_service_start(void);
/* Thread-safe status snapshot for the core/UI; no BLE operation in the caller. */
app_ble_state_t ble_service_get_state(void);
