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
    const int side = timer_side_from_orientation(state->orientation);
    if (side < 0) {
        /* Motion and flat poses never reset, pause or rearm this timer. */
        timer->last_observation_us = sample_us;
        return false;
    }
    if (state->stable_since_us <= 0 || state->stable_since_us > sample_us ||
        state->stable_since_us < timer->last_selection_us) {
        return false;
    }
    if (side == timer->view.selected_side) {
        timer->last_observation_us = sample_us;
        return false;
    }
    if (state->stable_since_us == timer->last_selection_us) {
        return false; /* One confirmation marker cannot identify two sides. */
    }
    timer->last_observation_us = sample_us;
    timer->last_selection_us = state->stable_since_us;
    timer->view = (app_view_t) {
        .state = APP_VIEW_RUNNING,
        .orientation = state->orientation,
        .selected_side = side,
        .remaining_seconds = timer_preset_minutes(side) * 60,
    };
    timer->deadline_us = now_us + (int64_t)timer->view.remaining_seconds * 1000000;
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
            timer->completed_seconds += timer_preset_minutes(timer->view.selected_side) * 60u;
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
    timer->view.state = APP_VIEW_INPUT_FAULT;
    timer->view.fault_reason = reason;
}
