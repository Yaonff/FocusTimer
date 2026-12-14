#include "input_health.h"

void input_health_init(input_health_t *health, int64_t now_us)
{
    *health = (input_health_t) {.last_sample_us = now_us};
}

bool input_health_check(input_health_t *health, esp_err_t read_result,
                        int64_t now_us, input_fault_t *fault)
{
    if (read_result == ESP_OK) {
        health->consecutive_errors = 0;
        health->last_sample_us = now_us;
        return false;
    }
    if (read_result == ESP_ERR_NOT_FINISHED) {
        health->consecutive_errors = 0;
        if (now_us - health->last_sample_us >= INPUT_DATA_TIMEOUT_US) {
            *fault = (input_fault_t) {
                .reason = INPUT_FAULT_NO_DATA,
                .error_code = ESP_ERR_TIMEOUT,
            };
            return true;
        }
        return false;
    }

    ++health->consecutive_errors;
    if (health->consecutive_errors >= INPUT_MAX_READ_ERRORS) {
        *fault = (input_fault_t) {
            .reason = INPUT_FAULT_I2C,
            .error_code = read_result,
        };
        return true;
    }
    return false;
}
