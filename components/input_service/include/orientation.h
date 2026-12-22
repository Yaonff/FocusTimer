#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "app_types.h"

#define ORIENTATION_CONFIRM_US 1000000LL
#define ORIENTATION_SCREEN_CONFIRM_US 350000LL
#define ORIENTATION_BREAK_CONFIRM_US 200000LL
#define ORIENTATION_MAX_SAMPLE_GAP_US 50000LL
#define ORIENTATION_STILL_DELTA_MG 60
#define ORIENTATION_BREAK_DELTA_MG 200

typedef struct {
    orientation_t candidate;
    orientation_t stable; /* Last confirmed direction, retained through motion. */
    int64_t candidate_since_us;
    int64_t last_sample_us;
    int64_t confirmed_since_us;
    int64_t motion_since_us;
    int64_t disrupted_at_us;
    int32_t anchor_mg[3];
    int32_t settled_mg[3];
    bool live_valid;
    bool have_anchor;
    bool have_settled;
    bool motion_active;
    bool motion_qualified;
} orientation_filter_t;

orientation_t orientation_classify_mg(int32_t x_mg, int32_t y_mg, int32_t z_mg);
void orientation_filter_reset(orientation_filter_t *filter);
void orientation_filter_check_timeout(orientation_filter_t *filter, int64_t now_us);
bool orientation_filter_update(orientation_filter_t *filter,
                               orientation_t instant, int64_t now_us);
/* Hardware path: verifies gravity direction and bounded variation over the
 * entire confirmation interval, so a slowly rotating side cannot settle. */
bool orientation_filter_update_mg(orientation_filter_t *filter, int32_t x_mg,
                                  int32_t y_mg, int32_t z_mg, int64_t now_us);
orientation_state_t orientation_filter_get_state(const orientation_filter_t *filter);
int64_t orientation_confirmation_us(orientation_t orientation);
void orientation_filter_invalidate(orientation_filter_t *filter);
