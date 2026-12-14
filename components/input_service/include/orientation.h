#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "app_types.h"

#define ORIENTATION_CONFIRM_US 350000LL
#define ORIENTATION_MAX_SAMPLE_GAP_US 50000LL

typedef struct {
    orientation_t candidate;
    orientation_t stable; /* Last confirmed direction, retained through motion. */
    int64_t candidate_since_us;
    int64_t last_sample_us;
    int64_t confirmed_since_us;
} orientation_filter_t;

orientation_t orientation_classify_mg(int32_t x_mg, int32_t y_mg, int32_t z_mg);
void orientation_filter_reset(orientation_filter_t *filter);
void orientation_filter_check_timeout(orientation_filter_t *filter, int64_t now_us);
bool orientation_filter_update(orientation_filter_t *filter,
                               orientation_t instant, int64_t now_us);
