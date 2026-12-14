#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "app_view.h"

#define TIMER_EVENT_FRESH_US 500000LL

typedef struct {
    app_view_t view;
    int64_t deadline_us;
    int64_t last_observation_us;
    int64_t last_selection_us;
    /* Monotonic totals for this boot, independent of alarm queue retries. */
    uint64_t completed_seconds;
    uint32_t completed_count;
    bool beep_queued;
    bool faulted;
} timer_model_t;

void timer_model_init(timer_model_t *timer);
/* True only when a different confirmed side starts a new countdown. */
bool timer_model_observe(timer_model_t *timer, const orientation_state_t *state,
                         int64_t sample_us, int64_t now_us);
/* Independent of sensor heartbeats. True requests a completion beep. */
bool timer_model_tick(timer_model_t *timer, int64_t now_us);
void timer_model_beep_queued(timer_model_t *timer);
void timer_model_fault(timer_model_t *timer, int reason, int64_t now_us);
