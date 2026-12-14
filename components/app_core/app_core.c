#include "app_core.h"

#include <stdbool.h>
#include "app_bus.h"
#include "buzzer_service.h"
#include "display_service.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "timer_model.h"
#include "focus_stats.h"
#include "ble_service.h"

static const char *TAG = "APP_CORE";
static TaskHandle_t s_core_task;

static void handle_event(timer_model_t *timer, const app_event_t *event)
{
    orientation_state_t state;
    switch (event->type) {
    case APP_EVENT_BOOT:
        ESP_LOGI(TAG, "Ready: stable side selects and starts 2/10/15/20 min.");
        return;
    case APP_EVENT_ORIENTATION_CONFIRMED:
        state = (orientation_state_t) {
            .orientation = event->data.orientation,
            .stable_since_us = event->timestamp_us,
        };
        break;
    case APP_EVENT_ORIENTATION_STATE:
        state = event->data.orientation_state;
        break;
    case APP_EVENT_INPUT_FAULT:
        timer_model_fault(timer, (int)event->data.input_fault.reason,
                           esp_timer_get_time());
        ESP_LOGW(TAG, "Input stopped: reason=%d error=%s; countdown frozen.",
                 (int)event->data.input_fault.reason,
                 esp_err_to_name(event->data.input_fault.error_code));
        return;
    default:
        return;
    }
    if (timer_model_observe(timer, &state, event->timestamp_us, esp_timer_get_time())) {
        ESP_LOGI(TAG, "Selected side=%d orientation=%d; restart at %u:00",
                 timer->view.selected_side, (int)timer->view.orientation,
                 (unsigned)(timer->view.remaining_seconds / 60));
    }
}

static bool views_equal(const app_view_t *a, const app_view_t *b)
{
    return a->state == b->state && a->orientation == b->orientation &&
           a->selected_side == b->selected_side &&
           a->remaining_seconds == b->remaining_seconds &&
           a->fault_reason == b->fault_reason && a->ble_state == b->ble_state;
}

static void advance_timer(timer_model_t *timer)
{
    if (!timer_model_tick(timer, esp_timer_get_time())) { return; }
    const esp_err_t err = buzzer_service_beep_once();
    if (err == ESP_OK) {
        timer_model_beep_queued(timer);
        ESP_LOGI(TAG, "Timer complete: side=%d; one beep queued.",
                 timer->view.selected_side);
    } else if (err != ESP_ERR_TIMEOUT) {
        ESP_ERROR_CHECK(err);
    }
}

static void core_task(void *arg)
{
    (void)arg;
    timer_model_t timer;
    timer_model_init(&timer);
    timer.view.ble_state = ble_service_get_state();
    uint32_t published_count = 0;
    app_view_t previous = timer.view;
    ESP_ERROR_CHECK(display_service_show(&timer.view));
    for (;;) {
        app_event_t event = {0};
        const esp_err_t err = app_bus_receive_wait(&event, 50);
        if (err != ESP_OK && err != ESP_ERR_TIMEOUT) {
            ESP_ERROR_CHECK(err);
        }
        if (err == ESP_OK && event.type == APP_EVENT_INPUT_FAULT) {
            /* A terminal fault freezes the timer before requesting any alarm. */
            handle_event(&timer, &event);
        } else {
            /* Finish an expired session before a simultaneous new selection. */
            advance_timer(&timer);
            if (err == ESP_OK) { handle_event(&timer, &event); }
        }
        if (timer.completed_count != published_count) {
            const esp_err_t saved = focus_stats_publish(timer.completed_seconds, timer.completed_count);
            if (saved != ESP_OK) {
                ESP_LOGE(TAG, "Statistics submission failed: %s", esp_err_to_name(saved));
            }
            published_count = timer.completed_count;
        }
        timer.view.ble_state = ble_service_get_state();
        if (!views_equal(&timer.view, &previous)) {
            ESP_ERROR_CHECK(display_service_show(&timer.view));
            previous = timer.view;
        }
    }
}

esp_err_t app_core_start(void)
{
    if (s_core_task != NULL) { return ESP_ERR_INVALID_STATE; }
    return xTaskCreate(core_task, "app_core", 4096, NULL, 5, &s_core_task) == pdPASS
               ? ESP_OK : ESP_ERR_NO_MEM;
}
