#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "app_bus.h"

#define INPUT_MAX_READ_ERRORS 3u
#define INPUT_DATA_TIMEOUT_US 500000LL

typedef struct {
    unsigned int consecutive_errors;
    int64_t last_sample_us;
} input_health_t;

void input_health_init(input_health_t *health, int64_t now_us);
/* Caller stops sampling on true; an UNKNOWN direction is still a fresh sample. */
bool input_health_check(input_health_t *health, esp_err_t read_result,
                        int64_t now_us, input_fault_t *fault);
