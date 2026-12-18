#include "orientation.h"
#include "timer_config.h"

static void clear_candidate(orientation_filter_t *filter)
{
    filter->candidate = ORIENTATION_UNKNOWN;
    filter->candidate_since_us = 0;
    filter->have_anchor = false;
}

void orientation_filter_invalidate(orientation_filter_t *filter)
{
    clear_candidate(filter);
    filter->live_valid = false;
    filter->motion_active = false;
    filter->motion_qualified = false;
}

int64_t orientation_confirmation_us(orientation_t orientation)
{
    const timer_face_role_t role = timer_role_from_orientation(orientation);
    return role == TIMER_FACE_PAUSE || role == TIMER_FACE_SCREEN_OFF ?
           ORIENTATION_SCREEN_CONFIRM_US : ORIENTATION_CONFIRM_US;
}

orientation_state_t orientation_filter_get_state(const orientation_filter_t *filter)
{
    return (orientation_state_t) {
        .orientation = filter->live_valid ? filter->stable : ORIENTATION_UNKNOWN,
        .stable_since_us = filter->live_valid ? filter->confirmed_since_us : 0,
        .disrupted_at_us = filter->disrupted_at_us,
    };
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
        orientation_filter_invalidate(filter);
    }
}

bool orientation_filter_update(orientation_filter_t *filter,
                               orientation_t instant, int64_t now_us)
{
    /* Convenience for already classified, ideal stationary samples in tests. */
    int32_t x = 0, y = 0, z = 0;
    switch (instant) {
    case ORIENTATION_X_POS: x = 1000; break;
    case ORIENTATION_X_NEG: x = -1000; break;
    case ORIENTATION_Y_POS: y = 1000; break;
    case ORIENTATION_Y_NEG: y = -1000; break;
    case ORIENTATION_Z_POS: z = 1000; break;
    case ORIENTATION_Z_NEG: z = -1000; break;
    default: break;
    }
    return orientation_filter_update_mg(filter, x, y, z, now_us);
}

static bool near_sample(const int32_t a[3], const int32_t b[3], int32_t delta)
{
    for (int i = 0; i < 3; ++i) {
        const int64_t difference = (int64_t)a[i] - b[i];
        if (difference < -delta || difference > delta) { return false; }
    }
    return true;
}

static void copy_sample(int32_t to[3], const int32_t from[3])
{
    for (int i = 0; i < 3; ++i) { to[i] = from[i]; }
}

bool orientation_filter_update_mg(orientation_filter_t *filter, int32_t x_mg,
                                  int32_t y_mg, int32_t z_mg, int64_t now_us)
{
    orientation_filter_check_timeout(filter, now_us);
    filter->last_sample_us = now_us;
    const int32_t sample[3] = {x_mg, y_mg, z_mg};
    orientation_t instant = orientation_classify_mg(x_mg, y_mg, z_mg);
    const bool disturbed = filter->have_settled &&
        (instant != filter->stable ||
         !near_sample(sample, filter->settled_mg, ORIENTATION_BREAK_DELTA_MG));
    if (disturbed) {
        if (!filter->motion_active) {
            filter->motion_active = true;
            filter->motion_qualified = false;
            filter->motion_since_us = now_us;
        }
        if (!filter->motion_qualified &&
            now_us - filter->motion_since_us >= ORIENTATION_BREAK_CONFIRM_US) {
            filter->motion_qualified = true;
            filter->disrupted_at_us = filter->motion_since_us;
        }
    } else {
        filter->motion_active = false;
        filter->motion_qualified = false;
    }
    /* Require proximity to a face normal, in addition to the broad classifier. */
    if (instant != ORIENTATION_UNKNOWN) {
        int primary = ((int)instant - 1) / 2;
        for (int i = 0; i < 3; ++i) {
            const int64_t magnitude = sample[i] < 0 ? -(int64_t)sample[i] : sample[i];
            if ((i == primary && magnitude < 850) || (i != primary && magnitude > 400)) {
                instant = ORIENTATION_UNKNOWN;
            }
        }
    }
    if (filter->live_valid && instant == filter->stable &&
        near_sample(sample, filter->settled_mg, ORIENTATION_STILL_DELTA_MG)) {
        return false;
    }
    filter->live_valid = false;
    if (instant == ORIENTATION_UNKNOWN) { clear_candidate(filter); return false; }
    if (instant != filter->candidate || !filter->have_anchor ||
        !near_sample(sample, filter->anchor_mg, ORIENTATION_STILL_DELTA_MG)) {
        filter->candidate = instant;
        filter->candidate_since_us = now_us;
        filter->have_anchor = true;
        copy_sample(filter->anchor_mg, sample);
    }
    if (now_us - filter->candidate_since_us < orientation_confirmation_us(instant)) {
        return false;
    }
    filter->stable = instant;
    filter->confirmed_since_us = now_us;
    filter->live_valid = true;
    filter->have_settled = true;
    filter->motion_active = false;
    filter->motion_qualified = false;
    copy_sample(filter->settled_mg, sample);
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
