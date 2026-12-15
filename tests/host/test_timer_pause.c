#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "timer_model.h"
#include "timer_config.h"
#include "orientation.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #c); return false; } } while (0)

static bool observe(timer_model_t *timer, orientation_t direction, int64_t time)
{
    const orientation_state_t state = {direction, time};
    return timer_model_observe(timer, &state, time, time);
}

static bool pause_resume_preserves_subsecond_time(void)
{
    timer_model_t timer;
    timer_model_init(&timer);
    const orientation_t top = timer_orientation_for_side(0);
    CHECK(observe(&timer, top, 1000000));
    CHECK(observe(&timer, TIMER_SCREEN_DOWN_ORIENTATION, 31234567));
    CHECK(timer.view.state == APP_VIEW_PAUSED && timer.view.selected_side == 0);
    CHECK(timer.paused_remaining_us == 89765433 && timer.view.remaining_seconds == 90);
    CHECK(timer.deadline_us == 0);
    CHECK(!timer_model_tick(&timer, 500000000));
    CHECK(timer.view.remaining_seconds == 90 && timer.completed_count == 0);
    CHECK(!observe(&timer, TIMER_SCREEN_DOWN_ORIENTATION, 501000000));
    CHECK(!observe(&timer, ORIENTATION_UNKNOWN, 502000000));
    CHECK(observe(&timer, top, 503000000));
    CHECK(timer.view.state == APP_VIEW_RUNNING && timer.paused_remaining_us == 0);
    CHECK(timer.deadline_us == 592765433);
    CHECK(!timer_model_tick(&timer, 592765432));
    CHECK(timer.view.remaining_seconds == 1);
    CHECK(timer_model_tick(&timer, 592765433));
    CHECK(timer.completed_seconds == 120 && timer.completed_count == 1);
    timer_model_beep_queued(&timer);
    CHECK(!timer_model_tick(&timer, 999000000));
    return true;
}

static bool paused_other_side_discards_old_session(void)
{
    timer_model_t timer;
    timer_model_init(&timer);
    CHECK(observe(&timer, timer_orientation_for_side(0), 1000000));
    CHECK(observe(&timer, TIMER_SCREEN_DOWN_ORIENTATION, 31000000));
    CHECK(observe(&timer, timer_orientation_for_side(1), 200000000));
    CHECK(timer.view.state == APP_VIEW_RUNNING && timer.view.selected_side == 1);
    CHECK(timer.view.remaining_seconds == 600 && timer.deadline_us == 800000000);
    CHECK(timer.completed_seconds == 0 && timer.completed_count == 0);
    CHECK(timer_model_tick(&timer, 800000000));
    CHECK(timer.completed_seconds == 600 && timer.completed_count == 1);
    return true;
}

static bool both_screen_faces_preserve_the_same_pause(void)
{
    timer_model_t timer;
    timer_model_init(&timer);
    CHECK(observe(&timer, timer_orientation_for_side(0), 1000000));
    CHECK(observe(&timer, TIMER_SCREEN_UP_ORIENTATION, 31234567));
    const int64_t remaining = timer.paused_remaining_us;
    CHECK(remaining == 89765433);
    CHECK(!observe(&timer, TIMER_SCREEN_DOWN_ORIENTATION, 80000000));
    CHECK(!timer_model_tick(&timer, 200000000));
    CHECK(timer.view.state == APP_VIEW_PAUSED && timer.paused_remaining_us == remaining);
    CHECK(!observe(&timer, TIMER_SCREEN_UP_ORIENTATION, 300000000));
    CHECK(!observe(&timer, ORIENTATION_UNKNOWN, 400000000));
    CHECK(timer.view.remaining_seconds == 90 && timer.completed_count == 0);
    CHECK(observe(&timer, timer_orientation_for_side(0), 503000000));
    CHECK(timer.deadline_us == 592765433);
    CHECK(timer_model_tick(&timer, timer.deadline_us));
    CHECK(timer.completed_count == 1 && timer.completed_seconds == 120);
    return true;
}

static bool paused_fault_blocks_resume(void)
{
    timer_model_t timer;
    timer_model_init(&timer);
    CHECK(observe(&timer, timer_orientation_for_side(0), 1000000));
    CHECK(observe(&timer, TIMER_SCREEN_UP_ORIENTATION, 31000000));
    CHECK(!observe(&timer, TIMER_SCREEN_DOWN_ORIENTATION, 60000000));
    timer_model_fault(&timer, 1, 70000000);
    CHECK(timer.view.state == APP_VIEW_INPUT_FAULT && timer.view.remaining_seconds == 90);
    CHECK(!observe(&timer, timer_orientation_for_side(0), 80000000));
    CHECK(!timer_model_tick(&timer, 999000000));
    CHECK(timer.completed_count == 0 && timer.completed_seconds == 0);
    return true;
}

static bool pause_face_is_not_a_countdown_and_completion_rearms(void)
{
    timer_model_t timer;
    timer_model_init(&timer);
    CHECK(!observe(&timer, TIMER_SCREEN_DOWN_ORIENTATION, 1000000));
    CHECK(!observe(&timer, TIMER_SCREEN_UP_ORIENTATION, 1500000));
    CHECK(timer.view.state == APP_VIEW_WAITING && timer.view.selected_side == -1);
    CHECK(observe(&timer, timer_orientation_for_side(0), 2000000));
    CHECK(timer_model_tick(&timer, timer.deadline_us));
    timer_model_beep_queued(&timer);
    CHECK(!observe(&timer, timer_orientation_for_side(0), 123000000));
    CHECK(!observe(&timer, ORIENTATION_UNKNOWN, 124000000));
    CHECK(!observe(&timer, timer_orientation_for_side(0), 125000000));
    CHECK(timer.view.state == APP_VIEW_COMPLETED);
    CHECK(!observe(&timer, TIMER_SCREEN_DOWN_ORIENTATION, 126000000));
    CHECK(observe(&timer, timer_orientation_for_side(0), 127000000));
    CHECK(timer.view.state == APP_VIEW_RUNNING && timer.view.remaining_seconds == 120);
    CHECK(timer.completed_count == 1 && timer.completed_seconds == 120);
    return true;
}

static void raw_sample(timer_model_t *timer, orientation_filter_t *filter,
                       orientation_t direction, int64_t now)
{
    int32_t x = 0, y = 0, z = 0;
    switch (direction) {
    case ORIENTATION_X_POS: x = 1000; break;
    case ORIENTATION_X_NEG: x = -1000; break;
    case ORIENTATION_Y_POS: y = 1000; break;
    case ORIENTATION_Y_NEG: y = -1000; break;
    case ORIENTATION_Z_POS: z = 1000; break;
    case ORIENTATION_Z_NEG: z = -1000; break;
    default: x = 710; y = 710; break;
    }
    orientation_filter_update(filter, orientation_classify_mg(x, y, z), now);
    const orientation_state_t state = {filter->stable, filter->confirmed_since_us};
    (void)timer_model_tick(timer, now);
    (void)timer_model_observe(timer, &state, now, now);
}

static bool lis3dsh_filter_controls_pause_only_after_confirmation(void)
{
    timer_model_t timer;
    orientation_filter_t filter;
    timer_model_init(&timer);
    orientation_filter_reset(&filter);
    for (int64_t now = 1000000; now <= 1350000; now += 10000) {
        raw_sample(&timer, &filter, timer_orientation_for_side(0), now);
    }
    CHECK(timer.view.state == APP_VIEW_RUNNING);
    const int64_t deadline = timer.deadline_us;
    for (int64_t now = 1360000; now <= 1660000; now += 10000) {
        raw_sample(&timer, &filter, TIMER_SCREEN_DOWN_ORIENTATION, now);
    }
    CHECK(timer.view.state == APP_VIEW_RUNNING && timer.deadline_us == deadline);
    raw_sample(&timer, &filter, ORIENTATION_UNKNOWN, 1670000);
    for (int64_t now = 1680000; now <= 2030000; now += 10000) {
        raw_sample(&timer, &filter, TIMER_SCREEN_DOWN_ORIENTATION, now);
    }
    CHECK(timer.view.state == APP_VIEW_PAUSED);
    const int64_t frozen = timer.paused_remaining_us;
    for (int64_t now = 2040000; now <= 2390000; now += 10000) {
        raw_sample(&timer, &filter, TIMER_SCREEN_UP_ORIENTATION, now);
    }
    CHECK(filter.stable == TIMER_SCREEN_UP_ORIENTATION);
    CHECK(timer.view.state == APP_VIEW_PAUSED && timer.paused_remaining_us == frozen);
    for (int64_t now = 2400000; now <= 2700000; now += 10000) {
        raw_sample(&timer, &filter, timer_orientation_for_side(0), now);
    }
    CHECK(timer.view.state == APP_VIEW_PAUSED && timer.paused_remaining_us == frozen);
    for (int64_t now = 2710000; now <= 2750000; now += 10000) {
        raw_sample(&timer, &filter, timer_orientation_for_side(0), now);
    }
    CHECK(timer.view.state == APP_VIEW_RUNNING && timer.deadline_us == 2750000 + frozen);
    CHECK(timer.completed_count == 0 && timer.completed_seconds == 0);
    return true;
}

int main(void)
{
    if (!timer_config_is_valid() || !timer_orientation_is_valid(TIMER_SCREEN_UP_ORIENTATION) ||
        !timer_orientation_is_valid(TIMER_SCREEN_DOWN_ORIENTATION)) {
        fputs("Invalid pause test configuration\n", stderr);
        return EXIT_FAILURE;
    }
    const struct { const char *name; bool (*run)(void); } cases[] = {
        {"exact pause/resume and completed-only statistics", pause_resume_preserves_subsecond_time},
        {"other countdown face replaces a paused incomplete session", paused_other_side_discards_old_session},
        {"screen up/down transitions preserve exactly one paused session", both_screen_faces_preserve_the_same_pause},
        {"paused fault blocks resume and completion", paused_fault_blocks_resume},
        {"pause startup, completed latch and confirmed rearm", pause_face_is_not_a_countdown_and_completion_rearms},
        {"LIS3DSH samples -> 350ms filter -> pause/resume", lis3dsh_filter_controls_pause_only_after_confirmation},
    };
    for (size_t i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        if (!cases[i].run()) { return EXIT_FAILURE; }
        printf("PASS: pause-up=%s pause-down=%s %s\n",
               timer_orientation_name(TIMER_SCREEN_UP_ORIENTATION),
               timer_orientation_name(TIMER_SCREEN_DOWN_ORIENTATION), cases[i].name);
    }
    return EXIT_SUCCESS;
}
