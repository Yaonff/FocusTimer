#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "board.h"
#include "board_i2c.h"
#include "app_bus.h"
#include "app_core.h"
#include "input_service.h"
#include "display_service.h"
#include "buzzer_service.h"
#include "focus_stats.h"
#include "ble_service.h"
#include "timer_config.h"

void app_main(void)
{
    const board_config_t *board = board_get_config();
    ESP_ERROR_CHECK(timer_config_is_valid() ? ESP_OK : ESP_ERR_INVALID_ARG);
    ESP_ERROR_CHECK(board_pins_are_valid() ? ESP_OK : ESP_ERR_INVALID_ARG);
    ESP_ERROR_CHECK(buzzer_service_start());

    ESP_LOGI("APP", "board=%s sensor=%s SDA=%d SCL=%d INT1=%d",
             board->name,
             board->accelerometer_model,
             board->accelerometer_sda_gpio,
             board->accelerometer_scl_gpio,
             board->accelerometer_int1_gpio);

    ESP_ERROR_CHECK(board_i2c_init());
    ESP_ERROR_CHECK(app_bus_init());
    esp_err_t sync_err = focus_stats_start();
    if (sync_err == ESP_OK) { sync_err = ble_service_start(); }
    if (sync_err != ESP_OK) {
        ESP_LOGE("APP", "Statistics/BLE unavailable: %s; local timer remains active.",
                 esp_err_to_name(sync_err));
    }
    ESP_ERROR_CHECK(display_service_start());
    ESP_ERROR_CHECK(app_core_start());

    const app_event_t boot = {
        .type = APP_EVENT_BOOT,
        .timestamp_us = esp_timer_get_time(),
    };
    ESP_ERROR_CHECK(app_bus_post(&boot));

    input_service_start();

    ESP_LOGI("APP", "Input service started.");
}
