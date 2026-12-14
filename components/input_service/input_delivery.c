#include "input_delivery.h"

#include <stddef.h>
#include "esp_log.h"

static const char *TAG = "INPUT";

esp_err_t input_delivery_init(input_delivery_t *delivery)
{
    if (delivery == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *delivery = (input_delivery_t) {0};
    delivery->pending = xQueueCreate(INPUT_PENDING_CAPACITY, sizeof(app_event_t));
    return delivery->pending != NULL ? ESP_OK : ESP_ERR_NO_MEM;
}

void input_delivery_stop(input_delivery_t *delivery, input_fault_reason_t reason,
                         esp_err_t error_code, int64_t timestamp_us)
{
    /* Latch the first fault, including after it has been successfully queued. */
    if (delivery->stopped) {
        return;
    }

    delivery->stopped = true;
    delivery->fault_pending = true;
    delivery->fault = (app_event_t) {
        .type = APP_EVENT_INPUT_FAULT,
        .timestamp_us = timestamp_us,
        .data.input_fault = {
            .reason = reason,
            .error_code = error_code,
        },
    };
}

esp_err_t input_delivery_confirm(input_delivery_t *delivery,
                                 orientation_t orientation, int64_t timestamp_us)
{
    if (delivery == NULL || delivery->pending == NULL ||
        orientation < ORIENTATION_X_POS || orientation > ORIENTATION_Z_NEG) {
        return ESP_ERR_INVALID_ARG;
    }
    if (delivery->stopped) {
        return ESP_ERR_INVALID_STATE;
    }

    const app_event_t event = {
        .type = APP_EVENT_ORIENTATION_CONFIRMED,
        .timestamp_us = timestamp_us,
        .data.orientation = orientation,
    };
    if (xQueueSend(delivery->pending, &event, 0) == pdPASS) {
        ESP_LOGI(TAG, "orientation pending: dir=%d t=%lldus",
                 (int)orientation, (long long)timestamp_us);
        return ESP_OK;
    }

    /* The full direction FIFO must not also be used to store its own fault. */
    input_delivery_stop(delivery, INPUT_FAULT_DELIVERY_OVERFLOW,
                        ESP_ERR_TIMEOUT, timestamp_us);
    ESP_LOGE(TAG, "Pending queue overflow: dir=%d pending=%u t=%lldus; "
                 "reading stopped; fault awaiting delivery.",
             (int)orientation, (unsigned int)INPUT_PENDING_CAPACITY,
             (long long)timestamp_us);
    return ESP_ERR_TIMEOUT;
}

esp_err_t input_delivery_pump(input_delivery_t *delivery)
{
    if (delivery == NULL || delivery->pending == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    app_event_t event = {0};
    if (xQueuePeek(delivery->pending, &event, 0) == pdTRUE) {
        const esp_err_t err = app_bus_post(&event);
        if (err == ESP_ERR_TIMEOUT) {
            ++delivery->orientation_post_timeouts;
            if (delivery->orientation_post_timeouts == 1) {
                ESP_LOGW(TAG, "Direction retained; BUS full. t=%lldus",
                         (long long)event.timestamp_us);
            }
            return ESP_OK;
        }
        if (err != ESP_OK) {
            return err;
        }
        if (xQueueReceive(delivery->pending, &event, 0) != pdTRUE) {
            return ESP_FAIL;
        }
        ESP_LOGI(TAG, "orientation queued: dir=%d t=%lldus",
                 (int)event.data.orientation, (long long)event.timestamp_us);
    }

    /* Preserve all retained directions before the terminal fault. */
    if (delivery->fault_pending && uxQueueMessagesWaiting(delivery->pending) == 0) {
        const esp_err_t err = app_bus_post(&delivery->fault);
        if (err == ESP_ERR_TIMEOUT) {
            ++delivery->fault_post_timeouts;
            if (delivery->fault_post_timeouts == 1) {
                ESP_LOGW(TAG, "Fault retained; BUS full. t=%lldus",
                         (long long)delivery->fault.timestamp_us);
            }
            return ESP_OK;
        }
        if (err != ESP_OK) {
            return err;
        }
        delivery->fault_pending = false;
        ESP_LOGE(TAG, "Input fault queued: reason=%d timeouts=%lu t=%lldus",
                 (int)delivery->fault.data.input_fault.reason,
                 (unsigned long)delivery->fault_post_timeouts,
                 (long long)delivery->fault.timestamp_us);
    }
    return ESP_OK;
}

bool input_delivery_finished(const input_delivery_t *delivery)
{
    return delivery->stopped && !delivery->fault_pending &&
           uxQueueMessagesWaiting(delivery->pending) == 0;
}
