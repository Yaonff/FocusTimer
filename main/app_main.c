#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_flash.h"
#include "esp_psram.h"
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
    uint32_t flash_bytes = 0;
    ESP_ERROR_CHECK(esp_flash_get_size(NULL, &flash_bytes));
    const size_t psram_bytes = esp_psram_is_initialized() ? esp_psram_get_size() : 0;
    ESP_LOGI("APP", "board=%s module=%s Flash=%lu PSRAM=%u bytes",
             board->name, board->module, (unsigned long)flash_bytes, (unsigned)psram_bytes);
    if (flash_bytes != BOARD_FLASH_BYTES || psram_bytes != BOARD_PSRAM_BYTES) {
        ESP_LOGE("APP", "N8R8 profile requires 8MB Flash and 8MB Octal PSRAM");
        ESP_ERROR_CHECK(ESP_ERR_INVALID_STATE);
    }
    ESP_ERROR_CHECK(buzzer_service_start());

    ESP_LOGI("APP", "board=%s sensor=%s SDA=%d SCL=%d INT1=%d",
             board->name,
             board->accelerometer_model,
             board->accelerometer_sda_gpio,
             board->accelerometer_scl_gpio,
             board->accelerometer_int1_gpio);
    ESP_LOGI("APP", "LCD CS=%d MOSI=%d SCLK=%d DC=%d RST=%d PWR_EN=%d BL_PWM=%d (%dHz, %d%%)",
             board->lcd_cs_gpio, board->lcd_mosi_gpio, board->lcd_sclk_gpio,
             board->lcd_dc_gpio, board->lcd_rst_gpio, board->lcd_power_en_gpio,
             board->lcd_backlight_gpio, board->lcd_backlight_pwm_hz,
             board->lcd_backlight_percent);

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
