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
#include "timer_config.h"

static const char *TAG = "APP_CORE";
static TaskHandle_t s_core_task;

static void handle_event(timer_model_t *timer, const app_event_t *event)
{
    orientation_state_t state;
    switch (event->type) {
    case APP_EVENT_BOOT:
        for (int side = 0; side < TIMER_SIDE_COUNT; ++side) {
            ESP_LOGI(TAG, "Map side=%d orientation=%s preset=%u min rotation=%d deg",
                     side, timer_orientation_name(timer_orientation_for_side(side)),
                     (unsigned)timer_preset_minutes(side), side * 90);
        }
        ESP_LOGI(TAG, "Screen-up=%s Screen-down=%s; both pause; countdown faces auto-start; complete sessions only.",
                 TIMER_SCREEN_UP_ORIENTATION == ORIENTATION_UNKNOWN ? "UNBOUND" :
                 timer_orientation_name(TIMER_SCREEN_UP_ORIENTATION),
                 TIMER_SCREEN_DOWN_ORIENTATION == ORIENTATION_UNKNOWN ? "UNBOUND" :
                 timer_orientation_name(TIMER_SCREEN_DOWN_ORIENTATION));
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
    const app_view_state_t previous_state = timer->view.state;
    const int previous_side = timer->view.selected_side;
    const int64_t previous_confirmation = timer->last_confirmation_us;
    const bool changed = timer_model_observe(timer, &state, event->timestamp_us, esp_timer_get_time());
    if (timer->last_confirmation_us != previous_confirmation) {
        ESP_LOGI(TAG, "Confirmed %s role=%s", timer_orientation_name(state.orientation),
                 timer_role_name(timer_role_from_orientation(state.orientation)));
    }
    if (changed) {
        if (timer->view.state == APP_VIEW_PAUSED) {
            ESP_LOGI(TAG, "Paused side=%d remaining=%us; no incomplete record saved.",
                     timer->view.selected_side, (unsigned)timer->view.remaining_seconds);
        } else if (timer->view.state == APP_VIEW_WAITING) {
            ESP_LOGI(TAG, "Non-timing face: discarded unfinished side=%d; waiting.", previous_side);
        } else if (timer->view.state == APP_VIEW_RUNNING) {
            const bool resumed = previous_state == APP_VIEW_PAUSED &&
                                 previous_side == timer->view.selected_side;
            ESP_LOGI(TAG, "%s side=%d orientation=%s remaining=%us",
                     resumed ? "Resumed" : "Started", timer->view.selected_side,
                     timer_orientation_name(timer->view.orientation),
                     (unsigned)timer->view.remaining_seconds);
        }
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
    if (!timer_config_is_valid()) { return ESP_ERR_INVALID_ARG; }
    return xTaskCreate(core_task, "app_core", 4096, NULL, 5, &s_core_task) == pdPASS
               ? ESP_OK : ESP_ERR_NO_MEM;
}
