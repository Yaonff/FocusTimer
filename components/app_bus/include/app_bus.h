#pragma once
#include <stdint.h>
#include "esp_err.h"
#include "app_types.h"

typedef enum {
    APP_EVENT_BOOT = 0,
    APP_EVENT_SHUTDOWN = 1,
    APP_EVENT_ORIENTATION_CONFIRMED = 2,
    APP_EVENT_INPUT_FAULT = 3,
    APP_EVENT_ORIENTATION_STATE = 4,
} app_event_type_t;

typedef enum {
    INPUT_FAULT_I2C = 1,
    INPUT_FAULT_DELIVERY_OVERFLOW = 2,
    INPUT_FAULT_TEST = 3,
    INPUT_FAULT_NO_DATA = 4,
} input_fault_reason_t;

typedef struct {
    input_fault_reason_t reason;
    esp_err_t error_code;
} input_fault_t;

typedef struct {
    app_event_type_t type;
    int64_t timestamp_us;

    union {
        orientation_t orientation;
        input_fault_t input_fault;
        orientation_state_t orientation_state;
    } data;
} app_event_t;
esp_err_t app_bus_init(void);
/* 任务中调用：立即发送，队列满时返回错误。 */
esp_err_t app_bus_post(const app_event_t *event);
/* 任务中调用：从队列取出事件；没有事件时阻塞等待 */
esp_err_t app_bus_receive(app_event_t *event);
/* Task context, bounded wait in milliseconds; ESP_ERR_TIMEOUT means no event. */
esp_err_t app_bus_receive_wait(app_event_t *event, uint32_t wait_ms);
/*
 * 仅在任务上下文调用。
 * 队列满时允许短时等待；wait_ms 为毫秒。
 * 成功表示事件已入队，不表示业务处理完成。
 */
esp_err_t app_bus_post_wait(const app_event_t *event, uint32_t wait_ms);
