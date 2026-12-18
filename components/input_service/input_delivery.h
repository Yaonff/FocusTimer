#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "app_bus.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#define INPUT_PENDING_CAPACITY 4u

/* Private to the sensor task. The ISR never reads or writes this object. */
typedef struct {
    QueueHandle_t pending;
    bool stopped;
    bool fault_pending;
    app_event_t fault;
    uint32_t orientation_post_timeouts;
    uint32_t fault_post_timeouts;
} input_delivery_t;

esp_err_t input_delivery_init(input_delivery_t *delivery);
esp_err_t input_delivery_confirm(input_delivery_t *delivery,
                                 orientation_t orientation, int64_t timestamp_us);
esp_err_t input_delivery_confirm_state(input_delivery_t *delivery,
                                       const orientation_state_t *state,
                                       int64_t timestamp_us);
void input_delivery_stop(input_delivery_t *delivery, input_fault_reason_t reason,
                         esp_err_t error_code, int64_t timestamp_us);
/* At most one direction and then one fault per call; never waits for bus space. */
esp_err_t input_delivery_pump(input_delivery_t *delivery);
/* True after every retained event has entered app_bus, not after consumption. */
bool input_delivery_finished(const input_delivery_t *delivery);
