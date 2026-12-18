#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "board.h"
#include "lcd_panel.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "freertos/task.h"

static uint32_t s_levels[49];
static unsigned s_delay, s_power_at, s_transfers, s_duty, s_pending_duty;
static bool s_bus, s_device, s_disconnected;
static int s_failure, s_token;

esp_err_t gpio_set_level(gpio_num_t pin, uint32_t level)
{
    assert(pin >= 0 && pin <= 48);
    if (pin == 8 && level == 1) {
        if (s_failure == 3) { s_failure = 0; return ESP_FAIL; }
        s_power_at = s_delay;
    }
    s_levels[pin] = level;
    return ESP_OK;
}
esp_err_t gpio_config(const gpio_config_t *config)
{
    if (config->pin_bit_mask & (1ULL << 10)) {
        if (config->mode == GPIO_MODE_OUTPUT) {
            assert(s_levels[8] == 1 && s_delay - s_power_at >= 20);
        } else { s_disconnected = true; }
    }
    assert(!(config->pin_bit_mask & (1ULL << 38)));
    return ESP_OK;
}
void vTaskDelay(TickType_t ticks) { s_delay += ticks * portTICK_PERIOD_MS; }
esp_err_t ledc_timer_config(const ledc_timer_config_t *config)
{
    assert(config->freq_hz >= 20000 && config->freq_hz <= 39000);
    assert(config->duty_resolution == 10);
    if (s_failure == 2) { s_failure = 0; return ESP_FAIL; }
    return ESP_OK;
}
esp_err_t ledc_channel_config(const ledc_channel_config_t *config)
{
    assert(config->gpio_num == 9 && config->duty == 0 && s_levels[8] == 0);
    s_duty = 0;
    return ESP_OK;
}
esp_err_t ledc_set_duty(int mode, int channel, uint32_t duty)
{
    (void)mode; (void)channel;
    assert(s_levels[8] == 1 && s_transfers > 0 && duty <= 1023);
    s_pending_duty = duty;
    return ESP_OK;
}
esp_err_t ledc_update_duty(int mode, int channel)
{
    (void)mode; (void)channel; s_duty = s_pending_duty; return ESP_OK;
}
esp_err_t ledc_stop(int mode, int channel, uint32_t idle)
{
    (void)mode; (void)channel; assert(idle == 0); s_duty = 0; return ESP_OK;
}
esp_err_t spi_bus_initialize(int host, const spi_bus_config_t *config, int dma)
{
    (void)dma; assert(host == SPI2_HOST && s_levels[8] == 1);
    assert(config->mosi_io_num == 11 && config->sclk_io_num == 12);
    s_bus = true; return ESP_OK;
}
esp_err_t spi_bus_add_device(int host, const spi_device_interface_config_t *config,
                             spi_device_handle_t *device)
{
    (void)host; assert(s_bus && config->clock_speed_hz == 10000000);
    *device = &s_token; s_device = true; return ESP_OK;
}
esp_err_t spi_device_polling_transmit(spi_device_handle_t device, spi_transaction_t *transaction)
{
    assert(device == &s_token && s_device && s_bus && s_levels[8] == 1);
    assert(transaction->length > 0 && transaction->tx_buffer != NULL && s_duty == 0);
    if (s_failure == 1) { s_failure = 0; return ESP_FAIL; }
    ++s_transfers; return ESP_OK;
}
esp_err_t spi_bus_remove_device(spi_device_handle_t device)
{
    assert(device == &s_token && s_device); s_device = false; return ESP_OK;
}
esp_err_t spi_bus_free(int host)
{
    (void)host; assert(s_bus && !s_device); s_bus = false; return ESP_OK;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    if (strcmp(argv[1], "spi-fail") == 0) { s_failure = 1; }
    if (strcmp(argv[1], "pwm-fail") == 0) { s_failure = 2; }
    if (strcmp(argv[1], "power-fail") == 0) { s_failure = 3; }
    assert(lcd_panel_set_backlight_percent(30) == ESP_ERR_INVALID_STATE);
    if (s_failure != 0) {
        assert(lcd_panel_init() == ESP_FAIL);
        assert(s_levels[8] == 0 && s_levels[9] == 0 && s_duty == 0);
        assert(!s_bus && !s_device && s_disconnected);
        assert(lcd_panel_set_backlight_percent(30) == ESP_ERR_INVALID_STATE);
        printf("PASS LCD %s keeps switches off and releases SPI\n", argv[1]);
    }
    assert(lcd_panel_init() == ESP_OK);
    assert(s_levels[8] == 1 && s_duty == 0 && s_transfers > 0);
    assert(lcd_panel_init() == ESP_ERR_INVALID_STATE);
    assert(lcd_panel_set_backlight_percent(101) == ESP_ERR_INVALID_ARG);
    assert(lcd_panel_set_backlight_percent(30) == ESP_OK && s_duty == 307);
    assert(lcd_panel_set_backlight_percent(0) == ESP_OK && s_duty == 0);
    puts("PASS LCD supply settles before SPI; backlight waits for an explicit rendered-frame enable");
    return 0;
}
