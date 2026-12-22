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

/* Diagnostics only: deadlines, pose confirmation and display delivery stay live. */
#define TIMER_STATUS_LOG_PERIOD_US 1000000LL

static const char *timer_state_name(app_view_state_t state)
{
    switch (state) {
    case APP_VIEW_WAITING: return "WAITING";
    case APP_VIEW_RUNNING: return "RUNNING";
    case APP_VIEW_PAUSED: return "PAUSED";
    case APP_VIEW_COMPLETED: return "DONE";
    case APP_VIEW_INPUT_FAULT: return "FAULT";
    default: return "INVALID";
    }
}

static void log_timer_status(const timer_model_t *timer, const char *action)
{
    ESP_LOGI(TAG, "%s state=%s side=%d task=%s confirmed=%s remaining=%02u:%02u screen=%s restart=%s completed=%lu",
             action, timer_state_name(timer->view.state), timer->view.selected_side,
             timer_orientation_name(timer->view.orientation),
             timer_orientation_name(timer->last_orientation),
             (unsigned)(timer->view.remaining_seconds / 60),
             (unsigned)(timer->view.remaining_seconds % 60),
             timer->view.screen_off ? "OFF" : "ON",
             timer->view.state != APP_VIEW_COMPLETED ? "N/A" :
                 timer->completion_rearmed ? "ARMED" : "LOCKED",
             (unsigned long)timer->completed_count);
}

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
        ESP_LOGI(TAG, "Screen-up=%s pauses; Screen-down=%s keeps counting with display off; no automatic repeat.",
                 TIMER_SCREEN_UP_ORIENTATION == ORIENTATION_UNKNOWN ? "UNBOUND" :
                 timer_orientation_name(TIMER_SCREEN_UP_ORIENTATION),
                 TIMER_SCREEN_DOWN_ORIENTATION == ORIENTATION_UNKNOWN ? "UNBOUND" :
                 timer_orientation_name(TIMER_SCREEN_DOWN_ORIENTATION));
        return;
    case APP_EVENT_ORIENTATION_CONFIRMED:
        state = event->data.orientation_state;
        /* Legacy synthetic confirmed events carry only the orientation. */
        if (state.stable_since_us == 0) { state.stable_since_us = event->timestamp_us; }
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
        log_timer_status(timer, "FAULT");
        return;
    default:
        return;
    }
    const app_view_t previous = timer->view;
    const bool previous_rearmed = timer->completion_rearmed;
    const int64_t previous_confirmation = timer->last_confirmation_us;
    const bool changed = timer_model_observe(timer, &state, event->timestamp_us, esp_timer_get_time());
    if (timer->last_confirmation_us != previous_confirmation) {
        ESP_LOGI(TAG, "POSE confirmed=%s role=%s", timer_orientation_name(state.orientation),
                 timer_role_name(timer_role_from_orientation(state.orientation)));
    }
    if (!previous_rearmed && timer->completion_rearmed) {
        log_timer_status(timer, "REARM");
    }
    if (changed) {
        if (timer->view.state == APP_VIEW_PAUSED && previous.state != APP_VIEW_PAUSED) {
            log_timer_status(timer, "PAUSE");
        } else if (timer->view.state == APP_VIEW_WAITING && previous.selected_side >= 0) {
            ESP_LOGI(TAG, "WAIT previous-side=%d; unfinished session discarded without record.",
                     previous.selected_side);
            log_timer_status(timer, "WAIT");
        } else if (timer->view.state == APP_VIEW_RUNNING &&
                   (previous.state != APP_VIEW_RUNNING || previous.selected_side != timer->view.selected_side)) {
            const bool resumed = previous.state == APP_VIEW_PAUSED &&
                                 previous.selected_side == timer->view.selected_side;
            if ((previous.state == APP_VIEW_RUNNING || previous.state == APP_VIEW_PAUSED) &&
                previous.selected_side != timer->view.selected_side) {
                ESP_LOGI(TAG, "SWITCH old-side=%d old-task=%s old-remaining=%02u:%02u -> side=%d; unfinished session discarded without record.",
                         previous.selected_side, timer_orientation_name(previous.orientation),
                         (unsigned)(previous.remaining_seconds / 60),
                         (unsigned)(previous.remaining_seconds % 60), timer->view.selected_side);
            }
            log_timer_status(timer, resumed ? "RESUME" : "START");
        } else if (previous.screen_off != timer->view.screen_off) {
            log_timer_status(timer, "DISPLAY");
        }
    }
}

static bool views_equal(const app_view_t *a, const app_view_t *b)
{
    return a->state == b->state && a->orientation == b->orientation &&
           a->selected_side == b->selected_side &&
           a->remaining_seconds == b->remaining_seconds &&
           a->fault_reason == b->fault_reason && a->ble_state == b->ble_state &&
           a->screen_off == b->screen_off;
}

static void advance_timer(timer_model_t *timer)
{
    const uint32_t previous_count = timer->completed_count;
    const bool needs_beep = timer_model_tick(timer, esp_timer_get_time());
    if (timer->completed_count != previous_count) {
        log_timer_status(timer, "DONE");
    }
    if (!needs_beep) { return; }
    const esp_err_t err = buzzer_service_beep_once();
    if (err == ESP_OK) {
        timer_model_beep_queued(timer);
        ESP_LOGI(TAG, "ALARM side=%d; one beep queued.",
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
    int64_t last_status_log_us = esp_timer_get_time();
    log_timer_status(&timer, "READY");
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
        const int64_t now_us = esp_timer_get_time();
        if (now_us - last_status_log_us >= TIMER_STATUS_LOG_PERIOD_US) {
            log_timer_status(&timer, "STATUS");
            last_status_log_us = now_us;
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
