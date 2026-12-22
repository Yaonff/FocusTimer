#include "display_service.h"

#include <stdbool.h>
#include "board.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "lcd_panel.h"
#include "display_renderer.h"

static QueueHandle_t s_mailbox;
static TaskHandle_t s_task;

static void display_task(void *arg)
{
    (void)arg;
    ESP_ERROR_CHECK(lcd_panel_init());
    display_renderer_t renderer;
    display_renderer_init(&renderer);
    for (;;) {
        app_view_t view;
        if (xQueueReceive(s_mailbox, &view, portMAX_DELAY) == pdTRUE) {
            ESP_ERROR_CHECK(display_renderer_show(&renderer, &view,
                (unsigned)board_get_config()->lcd_backlight_percent));
        }
    }
}

esp_err_t display_service_start(void)
{
    if (s_task != NULL) { return ESP_ERR_INVALID_STATE; }
    s_mailbox = xQueueCreate(1, sizeof(app_view_t));
    if (s_mailbox == NULL) { return ESP_ERR_NO_MEM; }
    if (xTaskCreate(display_task, "display", 4096, NULL, 3, &s_task) != pdPASS) {
        vQueueDelete(s_mailbox);
        s_mailbox = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t display_service_show(const app_view_t *view)
{
    if (view == NULL) { return ESP_ERR_INVALID_ARG; }
    if (s_mailbox == NULL) { return ESP_ERR_INVALID_STATE; }
    return xQueueOverwrite(s_mailbox, view) == pdPASS ? ESP_OK : ESP_FAIL;
}
