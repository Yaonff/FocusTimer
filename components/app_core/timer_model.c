#include "timer_model.h"
#include "timer_config.h"

void timer_model_init(timer_model_t *timer)
{
    *timer = (timer_model_t) {.view = {.selected_side = -1}};
}

bool timer_model_observe(timer_model_t *timer, const orientation_state_t *state,
                         int64_t sample_us, int64_t now_us)
{
    if (timer->faulted || sample_us < timer->last_observation_us ||
        sample_us > now_us || now_us - sample_us > TIMER_EVENT_FRESH_US ||
        state->orientation < ORIENTATION_UNKNOWN ||
        state->orientation > ORIENTATION_Z_NEG) {
        return false;
    }
    if (state->orientation == ORIENTATION_UNKNOWN) {
        /* A transition/shake is not a confirmed other face. */
        timer->last_observation_us = sample_us;
        return false;
    }
    if (state->stable_since_us <= 0 || state->stable_since_us > sample_us ||
        state->stable_since_us < timer->last_confirmation_us) {
        return false;
    }
    if (state->stable_since_us == timer->last_confirmation_us) {
        if (state->orientation == timer->last_orientation) {
            timer->last_observation_us = sample_us;
        }
        return false; /* Heartbeats and conflicting copies cannot switch state. */
    }
    const orientation_t previous_orientation = timer->last_orientation;
    timer->last_observation_us = sample_us;
    timer->last_confirmation_us = state->stable_since_us;
    timer->last_orientation = state->orientation;

    const timer_face_role_t role = timer_role_from_orientation(state->orientation);
    if (role == TIMER_FACE_PAUSE) {
        if (timer->view.state != APP_VIEW_RUNNING) { return false; }
        const int64_t remaining = timer->deadline_us - now_us;
        if (remaining <= 0) {
            /* Standalone callers also cannot pause an already-expired session. */
            (void)timer_model_tick(timer, now_us);
            return true;
        }
        timer->paused_remaining_us = remaining;
        timer->deadline_us = 0;
        timer->view.remaining_seconds = (uint32_t)((remaining + 999999) / 1000000);
        timer->view.state = APP_VIEW_PAUSED;
        return true;
    }
    if (role == TIMER_FACE_IDLE) {
        const bool had_session = timer->view.selected_side >= 0;
        const app_ble_state_t ble_state = timer->view.ble_state;
        timer->view = (app_view_t) {
            .state = APP_VIEW_WAITING, .selected_side = -1,
            .orientation = state->orientation, .ble_state = ble_state,
        };
        timer->deadline_us = 0;
        timer->paused_remaining_us = 0;
        timer->session_seconds = 0;
        timer->beep_queued = false;
        return had_session;
    }

    const int side = timer_side_from_orientation(state->orientation);
    if (side == timer->view.selected_side) {
        if (timer->view.state == APP_VIEW_PAUSED) {
            timer->deadline_us = now_us + timer->paused_remaining_us;
            timer->paused_remaining_us = 0;
            timer->view.state = APP_VIEW_RUNNING;
            return true;
        }
        if (timer->view.state != APP_VIEW_COMPLETED ||
            previous_orientation == state->orientation) { return false; }
        /* A completed face rearms only after a different confirmed pose. */
    }
    const app_ble_state_t ble_state = timer->view.ble_state;
    timer->session_seconds = timer_preset_minutes(side) * 60;
    timer->view = (app_view_t) {
        .state = APP_VIEW_RUNNING,
        .orientation = state->orientation,
        .selected_side = side,
        .remaining_seconds = timer->session_seconds,
        .ble_state = ble_state,
    };
    timer->deadline_us = now_us + (int64_t)timer->view.remaining_seconds * 1000000;
    timer->paused_remaining_us = 0;
    timer->beep_queued = false;
    return true;
}

bool timer_model_tick(timer_model_t *timer, int64_t now_us)
{
    if (timer->faulted) { return false; }
    if (timer->view.state == APP_VIEW_RUNNING) {
        const int64_t remaining = timer->deadline_us - now_us;
        if (remaining <= 0) {
            timer->view.remaining_seconds = 0;
            timer->view.state = APP_VIEW_COMPLETED;
            timer->completed_seconds += timer->session_seconds;
            ++timer->completed_count;
        } else {
            timer->view.remaining_seconds = (uint32_t)((remaining + 999999) / 1000000);
        }
    }
    return timer->view.state == APP_VIEW_COMPLETED && !timer->beep_queued;
}

void timer_model_beep_queued(timer_model_t *timer)
{
    if (timer->view.state == APP_VIEW_COMPLETED) {
        timer->beep_queued = true;
    }
}

void timer_model_fault(timer_model_t *timer, int reason, int64_t now_us)
{
    if (timer->faulted) { return; }
    if (timer->view.state == APP_VIEW_RUNNING) {
        const int64_t remaining = timer->deadline_us - now_us;
        timer->view.remaining_seconds = remaining > 0
            ? (uint32_t)((remaining + 999999) / 1000000) : 0;
    }
    timer->faulted = true;
    timer->deadline_us = 0;
    timer->paused_remaining_us = 0;
    timer->view.state = APP_VIEW_INPUT_FAULT;
    timer->view.fault_reason = reason;
}
