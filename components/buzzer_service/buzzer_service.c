#include "buzzer_service.h"

#include <stdint.h>
#include "board.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static QueueHandle_t s_commands;
static TaskHandle_t s_task;

static void buzzer_task(void *arg)
{
    (void)arg;
    const gpio_num_t gpio = (gpio_num_t)board_get_config()->buzzer_gpio;
    for (;;) {
        uint8_t command;
        if (xQueueReceive(s_commands, &command, portMAX_DELAY) == pdTRUE) {
            ESP_ERROR_CHECK(gpio_set_level(gpio, 1));
            ESP_LOGI("BUZZER", "5V buzzer enable: GPIO%d HIGH, 150ms", (int)gpio);
            TickType_t ticks = pdMS_TO_TICKS(150);
            vTaskDelay(ticks != 0 ? ticks : 1);
            ESP_ERROR_CHECK(gpio_set_level(gpio, 0));
            ESP_LOGI("BUZZER", "off: GPIO%d LOW", (int)gpio);
        }
    }
}

esp_err_t buzzer_service_start(void)
{
    if (s_task != NULL) { return ESP_ERR_INVALID_STATE; }
    const gpio_num_t gpio = (gpio_num_t)board_get_config()->buzzer_gpio;
    /* Preload the inactive output level before enabling output. */
    esp_err_t err = gpio_set_level(gpio, 0);
    if (err != ESP_OK) { return err; }
    const gpio_config_t config = {
        .pin_bit_mask = 1ULL << gpio,
        .mode = GPIO_MODE_OUTPUT,
    };
    err = gpio_config(&config);
    if (err != ESP_OK) { return err; }
    s_commands = xQueueCreate(1, sizeof(uint8_t));
    if (s_commands == NULL) { return ESP_ERR_NO_MEM; }
    if (xTaskCreate(buzzer_task, "buzzer", 2048, NULL, 4, &s_task) != pdPASS) {
        vQueueDelete(s_commands);
        s_commands = NULL;
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI("BUZZER", "ready: GPIO%d LOW, active HIGH via AO3400A", (int)gpio);
    return ESP_OK;
}

esp_err_t buzzer_service_beep_once(void)
{
    if (s_commands == NULL) { return ESP_ERR_INVALID_STATE; }
    const uint8_t command = 1;
    return xQueueSend(s_commands, &command, 0) == pdTRUE
               ? ESP_OK : ESP_ERR_TIMEOUT;
}
