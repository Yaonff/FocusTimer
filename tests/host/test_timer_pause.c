#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "timer_model.h"
#include "timer_config.h"
#include "orientation.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #c); return false; } } while (0)

static bool observe(timer_model_t *timer, orientation_t direction, int64_t time)
{
    const orientation_state_t state = {.orientation = direction, .stable_since_us = time};
    return timer_model_observe(timer, &state, time, time);
}

static void sample(timer_model_t *timer, orientation_filter_t *filter,
                   orientation_t direction, int64_t now)
{
    (void)orientation_filter_update(filter, direction, now);
    const orientation_state_t state = orientation_filter_get_state(filter);
    if (timer_model_tick(timer, now)) { timer_model_beep_queued(timer); }
    (void)timer_model_observe(timer, &state, now, now);
}

static void hold(timer_model_t *timer, orientation_filter_t *filter,
                 orientation_t direction, int64_t start, int64_t duration)
{
    for (int64_t t = start; t <= start + duration; t += 10000) {
        sample(timer, filter, direction, t);
    }
}

static bool up_pauses_down_resumes_exact_time(void)
{
    timer_model_t timer;
    timer_model_init(&timer);
    CHECK(observe(&timer, timer_orientation_for_side(0), 1000000));
    CHECK(observe(&timer, TIMER_SCREEN_UP_ORIENTATION, 31234567));
    CHECK(timer.view.state == APP_VIEW_PAUSED && !timer.view.screen_off);
    CHECK(timer.paused_remaining_us == 89765433);
    CHECK(!timer_model_tick(&timer, 80000000));
    CHECK(observe(&timer, TIMER_SCREEN_DOWN_ORIENTATION, 100000000));
    CHECK(timer.view.state == APP_VIEW_RUNNING && timer.view.screen_off);
    CHECK(timer.deadline_us == 189765433);
    CHECK(!timer_model_tick(&timer, 189765432));
    CHECK(timer_model_tick(&timer, 189765433));
    CHECK(timer.view.state == APP_VIEW_COMPLETED && timer.view.screen_off);
    CHECK(timer.completed_count == 1 && timer.completed_seconds == 120);
    timer_model_beep_queued(&timer);
    CHECK(!timer_model_tick(&timer, 999000000));
    return true;
}

static bool downward_flip_through_side_preserves_original_session(void)
{
    timer_model_t timer;
    orientation_filter_t filter;
    timer_model_init(&timer);
    orientation_filter_reset(&filter);
    const orientation_t a = timer_orientation_for_side(0);
    const orientation_t b = timer_orientation_for_side(1);
    hold(&timer, &filter, a, 1000000, 1000000);
    CHECK(timer.view.state == APP_VIEW_RUNNING && timer.view.selected_side == 0);
    const int64_t deadline = timer.deadline_us;
    hold(&timer, &filter, TIMER_SCREEN_DOWN_ORIENTATION, 2010000, 350000);
    CHECK(timer.view.screen_off && timer.deadline_us == deadline);
    hold(&timer, &filter, b, 2370000, 400000);
    CHECK(timer.view.selected_side == 0 && timer.deadline_us == deadline);
    hold(&timer, &filter, TIMER_SCREEN_UP_ORIENTATION, 2780000, 350000);
    CHECK(timer.view.state == APP_VIEW_PAUSED && !timer.view.screen_off);
    CHECK(timer.view.selected_side == 0 && timer.paused_remaining_us == deadline - 3130000);
    CHECK(timer.completed_count == 0);
    hold(&timer, &filter, b, 3140000, 990000);
    CHECK(timer.view.state == APP_VIEW_PAUSED && timer.view.selected_side == 0);
    sample(&timer, &filter, b, 4140000);
    CHECK(timer.view.state == APP_VIEW_RUNNING && timer.view.selected_side == 1);
    CHECK(timer.deadline_us == 604140000 && timer.completed_count == 0);
    return true;
}

static bool done_requires_real_disruption_then_same_face_settling(void)
{
    timer_model_t timer;
    orientation_filter_t filter;
    timer_model_init(&timer);
    orientation_filter_reset(&filter);
    const orientation_t a = timer_orientation_for_side(0);
    hold(&timer, &filter, a, 1000000, 1000000);
    const int64_t deadline = timer.deadline_us;
    hold(&timer, &filter, a, 2010000, deadline + 2000000 - 2010000);
    CHECK(timer.view.state == APP_VIEW_COMPLETED && timer.completed_count == 1);
    CHECK(!timer.completion_rearmed);
    /* A 100ms glitch cannot arm the next round. */
    hold(&timer, &filter, ORIENTATION_UNKNOWN, deadline + 2010000, 100000);
    hold(&timer, &filter, a, deadline + 2120000, 1000000);
    CHECK(timer.view.state == APP_VIEW_COMPLETED && !timer.completion_rearmed);
    /* A read failure/gap and same-face re-confirmation cannot arm it either. */
    orientation_filter_invalidate(&filter);
    hold(&timer, &filter, a, deadline + 4000000, 1000000);
    CHECK(timer.view.state == APP_VIEW_COMPLETED && !timer.completion_rearmed);
    /* A real, qualified lift after DONE may rearm the same face. */
    hold(&timer, &filter, ORIENTATION_UNKNOWN, deadline + 5010000, 200000);
    CHECK(timer.completion_rearmed && timer.view.state == APP_VIEW_COMPLETED);
    hold(&timer, &filter, a, deadline + 5220000, 990000);
    CHECK(timer.view.state == APP_VIEW_COMPLETED);
    sample(&timer, &filter, a, deadline + 6220000);
    CHECK(timer.view.state == APP_VIEW_RUNNING && timer.view.selected_side == 0);
    CHECK(timer.view.remaining_seconds == 120 && timer.completed_count == 1);
    CHECK(timer.deadline_us == deadline + 126220000);
    return true;
}

static bool precompletion_motion_does_not_arm_a_future_restart(void)
{
    timer_model_t timer;
    orientation_filter_t filter;
    timer_model_init(&timer);
    orientation_filter_reset(&filter);
    const orientation_t a = timer_orientation_for_side(0);
    hold(&timer, &filter, a, 1000000, 1000000);
    const int64_t deadline = timer.deadline_us;
    hold(&timer, &filter, a, 2010000, deadline - 110000 - 2010000);
    hold(&timer, &filter, ORIENTATION_UNKNOWN, deadline - 100000, 300000);
    CHECK(timer.view.state == APP_VIEW_COMPLETED && !timer.completion_rearmed);
    hold(&timer, &filter, a, deadline + 210000, 1000000);
    CHECK(timer.view.state == APP_VIEW_COMPLETED && timer.completed_count == 1);
    return true;
}

static bool screen_faces_never_create_or_repeat_a_session(void)
{
    timer_model_t timer;
    timer_model_init(&timer);
    CHECK(observe(&timer, TIMER_SCREEN_DOWN_ORIENTATION, 1000000));
    CHECK(timer.view.state == APP_VIEW_WAITING && timer.view.screen_off);
    CHECK(observe(&timer, TIMER_SCREEN_UP_ORIENTATION, 1500000));
    CHECK(timer.view.state == APP_VIEW_WAITING && !timer.view.screen_off);
    CHECK(observe(&timer, timer_orientation_for_side(0), 2000000));
    CHECK(timer_model_tick(&timer, timer.deadline_us));
    timer_model_beep_queued(&timer);
    CHECK(observe(&timer, TIMER_SCREEN_DOWN_ORIENTATION, 123000000));
    CHECK(timer.view.state == APP_VIEW_COMPLETED && timer.view.screen_off);
    CHECK(observe(&timer, TIMER_SCREEN_UP_ORIENTATION, 124000000));
    CHECK(timer.view.state == APP_VIEW_COMPLETED && !timer.view.screen_off);
    CHECK(observe(&timer, timer_orientation_for_side(0), 125000000));
    CHECK(timer.view.state == APP_VIEW_RUNNING && timer.completed_count == 1);
    return true;
}

static bool faults_wake_the_screen_and_prevent_resume(void)
{
    timer_model_t timer;
    timer_model_init(&timer);
    CHECK(observe(&timer, timer_orientation_for_side(0), 1000000));
    CHECK(observe(&timer, TIMER_SCREEN_DOWN_ORIENTATION, 31000000));
    CHECK(timer.view.screen_off && timer.view.state == APP_VIEW_RUNNING);
    timer_model_fault(&timer, 1, 40000000);
    CHECK(timer.view.state == APP_VIEW_INPUT_FAULT && !timer.view.screen_off);
    CHECK(timer.view.remaining_seconds == 81);
    CHECK(!observe(&timer, timer_orientation_for_side(0), 50000000));
    CHECK(!timer_model_tick(&timer, 999000000));
    CHECK(timer.completed_count == 0 && timer.completed_seconds == 0);
    return true;
}

int main(void)
{
    if (!timer_config_is_valid() ||
        !timer_orientation_is_valid(TIMER_SCREEN_UP_ORIENTATION) ||
        !timer_orientation_is_valid(TIMER_SCREEN_DOWN_ORIENTATION)) { return EXIT_FAILURE; }
    const struct { const char *name; bool (*run)(void); } cases[] = {
        {"up pauses, down resumes, dark completion counts once", up_pauses_down_resumes_exact_time},
        {"down -> intermediate side -> up preserves the original task", downward_flip_through_side_preserves_original_session},
        {"DONE needs real motion after completion and 1s re-settling", done_requires_real_disruption_then_same_face_settling},
        {"motion already underway at completion cannot rearm", precompletion_motion_does_not_arm_a_future_restart},
        {"screen faces cannot create or repeat a task", screen_faces_never_create_or_repeat_a_session},
        {"fault wakes the screen and blocks all resume", faults_wake_the_screen_and_prevent_resume},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        if (!cases[i].run()) { return EXIT_FAILURE; }
        printf("PASS: up=%s down=%s %s\n",
               timer_orientation_name(TIMER_SCREEN_UP_ORIENTATION),
               timer_orientation_name(TIMER_SCREEN_DOWN_ORIENTATION), cases[i].name);
    }
    return EXIT_SUCCESS;
}
