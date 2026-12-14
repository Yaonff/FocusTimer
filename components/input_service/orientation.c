#include "orientation.h"

static void clear_candidate(orientation_filter_t *filter)
{
    filter->candidate = ORIENTATION_UNKNOWN;
    filter->candidate_since_us = 0;
}

void orientation_filter_reset(orientation_filter_t *filter)
{
    *filter = (orientation_filter_t) {0};
}

void orientation_filter_check_timeout(orientation_filter_t *filter, int64_t now_us)
{
    if (now_us < filter->last_sample_us ||
        now_us - filter->last_sample_us > ORIENTATION_MAX_SAMPLE_GAP_US) {
        /* A gap breaks a pending turn, never the last confirmed selection. */
        clear_candidate(filter);
    }
}

bool orientation_filter_update(orientation_filter_t *filter,
                               orientation_t instant, int64_t now_us)
{
    orientation_filter_check_timeout(filter, now_us);
    filter->last_sample_us = now_us;
    if (instant <= ORIENTATION_UNKNOWN || instant > ORIENTATION_Z_NEG ||
        instant == filter->stable) {
        clear_candidate(filter);
        return false;
    }
    if (instant != filter->candidate) {
        filter->candidate = instant;
        filter->candidate_since_us = now_us;
    }
    if (now_us - filter->candidate_since_us < ORIENTATION_CONFIRM_US) {
        return false;
    }
    filter->stable = instant;
    filter->confirmed_since_us = now_us;
    clear_candidate(filter);
    return true;
}

orientation_t orientation_classify_mg(int32_t x_mg, int32_t y_mg, int32_t z_mg)
{
    /* Bound before squaring, including INT32_MIN/MAX from other callers. */
    if (x_mg < -1500 || x_mg > 1500 || y_mg < -1500 || y_mg > 1500 ||
        z_mg < -1500 || z_mg > 1500) {
        return ORIENTATION_UNKNOWN;
    }
    const int32_t norm2 = x_mg * x_mg + y_mg * y_mg + z_mg * z_mg;
    if (norm2 < 450000 || norm2 > 1800000) {
        return ORIENTATION_UNKNOWN;
    }
    const int32_t ax = x_mg < 0 ? -x_mg : x_mg;
    const int32_t ay = y_mg < 0 ? -y_mg : y_mg;
    const int32_t az = z_mg < 0 ? -z_mg : z_mg;
    /* Same side thresholds as st7796-orientation, in integer mg. */
    if (az <= 620) {
        if (ay >= 720 && ay * 4 > ax * 5) {
            return y_mg > 0 ? ORIENTATION_Y_POS : ORIENTATION_Y_NEG;
        }
        if (ax >= 720 && ax * 4 > ay * 5) {
            return x_mg > 0 ? ORIENTATION_X_POS : ORIENTATION_X_NEG;
        }
    }
    if (az >= 720 && az * 4 > ax * 5 && az * 4 > ay * 5) {
        return z_mg > 0 ? ORIENTATION_Z_POS : ORIENTATION_Z_NEG;
    }
    return ORIENTATION_UNKNOWN;
}
