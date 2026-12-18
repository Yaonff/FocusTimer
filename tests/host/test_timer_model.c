#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "app_bus.h"
#include "timer_model.h"
#include "timer_config.h"
#include "orientation.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #c); return false; } } while (0)

static bool report(timer_model_t *timer, orientation_t direction,
                   int64_t since, int64_t sample, int64_t now)
{
    const orientation_state_t state = {.orientation = direction, .stable_since_us = since};
    return timer_model_observe(timer, &state, sample, now);
}

static bool presets_and_flat_startup(void)
{
    const orientation_t directions[] = {ORIENTATION_Y_POS, ORIENTATION_X_POS,
                                       ORIENTATION_Y_NEG, ORIENTATION_X_NEG};
    const uint32_t seconds[] = {120, 600, 900, 1200};
    for (int i = 0; i < 4; ++i) {
        timer_model_t timer;
        timer_model_init(&timer);
        CHECK(timer.view.selected_side == -1 && timer.view.state == APP_VIEW_WAITING);
        CHECK(!report(&timer, ORIENTATION_Z_POS, 100, 100, 100));
        (void)report(&timer, ORIENTATION_Z_NEG, 200, 200, 200);
        CHECK(!timer_model_tick(&timer, 300));
        CHECK(report(&timer, directions[i], 1000000, 1000000, 1000000));
        CHECK(timer.view.selected_side == i && timer.view.remaining_seconds == seconds[i]);
        CHECK(timer.deadline_us == 1000000 + (int64_t)seconds[i] * 1000000);
    }
    return true;
}

static bool motion_and_same_side_keep_deadline(void)
{
    timer_model_t timer;
    timer_model_init(&timer);
    CHECK(report(&timer, ORIENTATION_Y_POS, 1000000, 1000000, 1000000));
    const int64_t deadline = timer.deadline_us;
    CHECK(!report(&timer, ORIENTATION_UNKNOWN, 0, 2000000, 2000000));
    CHECK(!report(&timer, ORIENTATION_UNKNOWN, 0, 3000000, 3000000));
    CHECK(!report(&timer, ORIENTATION_Y_POS, 4000000, 4000000, 4000000));
    CHECK(timer.deadline_us == deadline);
    CHECK(!timer_model_tick(&timer, 4500000));
    CHECK(timer.view.remaining_seconds == 117 && timer.view.state == APP_VIEW_RUNNING);
    return true;
}

static bool autonomous_expiry_retry_and_rearm(void)
{
    timer_model_t timer;
    timer_model_init(&timer);
    CHECK(report(&timer, ORIENTATION_Y_POS, 1000000, 1000000, 1000000));
    const int64_t deadline = timer.deadline_us;
    CHECK(!timer_model_tick(&timer, deadline - 1));
    CHECK(timer.view.remaining_seconds == 1);
    CHECK(timer_model_tick(&timer, deadline));
    CHECK(timer.view.state == APP_VIEW_COMPLETED && timer.view.remaining_seconds == 0);
    CHECK(timer_model_tick(&timer, deadline + 100000)); /* Queue-full retry. */
    CHECK(timer.completed_count == 1 && timer.completed_seconds == 120);
    timer_model_beep_queued(&timer);
    CHECK(!timer_model_tick(&timer, deadline + 200000));
    CHECK(!report(&timer, ORIENTATION_UNKNOWN, 0, deadline + 300000, deadline + 300000));
    CHECK(!report(&timer, ORIENTATION_UNKNOWN, 0, deadline + 400000, deadline + 400000));
    CHECK(!report(&timer, ORIENTATION_Y_POS, deadline + 500000, deadline + 500000, deadline + 500000));
    CHECK(!timer_model_tick(&timer, deadline + 600000));
    CHECK(timer.view.state == APP_VIEW_COMPLETED && timer.beep_queued);
    CHECK(report(&timer, ORIENTATION_X_POS, deadline + 700000, deadline + 700000, deadline + 700000));
    CHECK(timer.view.remaining_seconds == 600 && !timer.beep_queued);
    CHECK(timer_model_tick(&timer, timer.deadline_us));
    CHECK(timer.completed_count == 2 && timer.completed_seconds == 720);
    return true;
}

static bool stale_and_invalid_observations(void)
{
    timer_model_t timer;
    timer_model_init(&timer);
    CHECK(!report(&timer, ORIENTATION_X_POS, 0, 1000000, 1000000));
    CHECK(!report(&timer, ORIENTATION_X_POS, 2000000, 1000000, 1000000));
    CHECK(!report(&timer, (orientation_t)99, 1000000, 1000000, 1000000));
    CHECK(!report(&timer, ORIENTATION_X_POS, 1000000, 1000000, 1500001));
    CHECK(!report(&timer, ORIENTATION_X_POS, 2000000, 2000000, 1900000));
    CHECK(report(&timer, ORIENTATION_Y_POS, 3000000, 3000000, 3000000));
    const int64_t deadline = timer.deadline_us;
    CHECK(!report(&timer, ORIENTATION_X_POS, 2000000, 2900000, 3100000));
    CHECK(!report(&timer, ORIENTATION_X_POS, 3000000, 3200000, 3200000));
    CHECK(!report(&timer, ORIENTATION_X_POS, 1000000, 3300000, 3300000));
    CHECK(timer.deadline_us == deadline && timer.view.selected_side == 0);
    return true;
}

static bool terminal_fault_freezes_and_blocks_beep(void)
{
    timer_model_t timer;
    timer_model_init(&timer);
    CHECK(report(&timer, ORIENTATION_Y_POS, 1000000, 1000000, 1000000));
    timer_model_fault(&timer, INPUT_FAULT_I2C, 4000000);
    CHECK(timer.view.remaining_seconds == 117);
    CHECK(timer.view.state == APP_VIEW_INPUT_FAULT && timer.view.selected_side == 0);
    CHECK(timer.view.fault_reason == INPUT_FAULT_I2C);
    CHECK(!timer_model_tick(&timer, 200000000));
    CHECK(!report(&timer, ORIENTATION_X_POS, 201000000, 201000000, 201000000));
    CHECK(timer.view.remaining_seconds == 117 && !timer.beep_queued);
    CHECK(timer.completed_count == 0 && timer.completed_seconds == 0);
    timer_model_init(&timer);
    CHECK(report(&timer, ORIENTATION_Y_POS, 1000000, 1000000, 1000000));
    timer_model_fault(&timer, INPUT_FAULT_I2C, timer.deadline_us);
    CHECK(timer.completed_count == 0); /* Fault wins at the deadline. */
    return true;
}

static void feed(timer_model_t *timer, orientation_filter_t *filter,
                 int x, int y, int z, int64_t now)
{
    orientation_filter_update_mg(filter, x, y, z, now);
    const orientation_state_t state = orientation_filter_get_state(filter);
    (void)timer_model_tick(timer, now);
    timer_model_observe(timer, &state, now, now);
}

static bool real_filter_through_shaking_and_turn(void)
{
    timer_model_t timer;
    orientation_filter_t filter;
    timer_model_init(&timer);
    orientation_filter_reset(&filter);
    for (int64_t t = 350000; t <= 1350000; t += 10000) {
        feed(&timer, &filter, 0, 950, 100, t);
    }
    CHECK(timer.view.selected_side == 0);
    const int64_t deadline = timer.deadline_us;
    for (int64_t t = 1360000; t <= 2000000; t += 10000) {
        if (t % 30000 == 0) { feed(&timer, &filter, 710, 710, 0, t); }
        else { feed(&timer, &filter, 400, 880, 120, t); }
    }
    CHECK(timer.deadline_us == deadline && timer.view.selected_side == 0);
    for (int64_t t = 2010000; t <= 2300000; t += 10000) {
        feed(&timer, &filter, 970, 0, 100, t); /* Too short to change. */
    }
    feed(&timer, &filter, 710, 710, 0, 2310000);
    CHECK(timer.view.selected_side == 0 && timer.deadline_us == deadline);
    for (int64_t t = 2320000; t <= 3320000; t += 10000) {
        feed(&timer, &filter, 970, 0, 100, t);
    }
    CHECK(timer.view.selected_side == 1 && timer.view.remaining_seconds == 600);
    CHECK(timer.deadline_us == 3320000 + 600000000LL);
    CHECK(timer.completed_count == 0 && timer.completed_seconds == 0);
    return true;
}

static bool non_countdown_faces_follow_configuration(void)
{
    const orientation_t neutral[] = {ORIENTATION_Z_POS, ORIENTATION_Z_NEG};
    for (size_t i = 0; i < sizeof(neutral)/sizeof(neutral[0]); ++i) {
        timer_model_t timer;
        timer_model_init(&timer);
        const timer_face_role_t role = timer_role_from_orientation(neutral[i]);
        const bool pauses = role == TIMER_FACE_PAUSE;
        const bool screen_off = role == TIMER_FACE_SCREEN_OFF;
        CHECK(report(&timer, ORIENTATION_Y_POS, 1000000, 1000000, 1000000));
        CHECK(!timer_model_tick(&timer, 10000000));
        CHECK(report(&timer, neutral[i], 11000000, 11000000, 11000000));
        if (screen_off) {
            CHECK(timer.view.state == APP_VIEW_RUNNING && timer.view.screen_off);
            CHECK(timer.deadline_us == 121000000);
            CHECK(!timer_model_tick(&timer, 120999999));
            CHECK(timer_model_tick(&timer, 121000000));
            CHECK(timer.completed_count == 1 && timer.completed_seconds == 120);
            continue;
        }
        CHECK(timer.view.state == (pauses ? APP_VIEW_PAUSED : APP_VIEW_WAITING));
        CHECK(timer.view.selected_side == (pauses ? 0 : -1));
        CHECK(timer.deadline_us == 0 && timer.view.remaining_seconds == (pauses ? 110u : 0u));
        CHECK(!timer_model_tick(&timer, 200000000));
        CHECK(timer.completed_count == 0 && timer.completed_seconds == 0);
        CHECK(report(&timer, ORIENTATION_Y_POS, 201000000, 201000000, 201000000));
        CHECK(timer.view.remaining_seconds == (pauses ? 110u : 120u));
        CHECK(timer.deadline_us == (pauses ? 311000000 : 321000000));
    }
    return true;
}

static bool completed_face_rearms_after_confirmed_departure(void)
{
    timer_model_t timer;
    timer_model_init(&timer);
    CHECK(report(&timer, ORIENTATION_Y_POS, 1000000, 1000000, 1000000));
    CHECK(timer_model_tick(&timer, timer.deadline_us));
    timer_model_beep_queued(&timer);
    (void)report(&timer, ORIENTATION_Z_POS, 122000000, 122000000, 122000000);
    CHECK(report(&timer, ORIENTATION_Y_POS, 123000000, 123000000, 123000000));
    CHECK(timer.view.state == APP_VIEW_RUNNING && timer.view.remaining_seconds == 120);
    CHECK(timer.completed_count == 1 && timer.completed_seconds == 120);
    return true;
}

int main(void)
{
    const struct { const char *name; bool (*run)(void); } cases[] = {
        {"four presets and flat startup", presets_and_flat_startup},
        {"motion and same-side markers preserve deadline", motion_and_same_side_keep_deadline},
        {"autonomous expiry, retry, completion latch and rearm", autonomous_expiry_retry_and_rearm},
        {"reject stale, future and invalid face events", stale_and_invalid_observations},
        {"terminal fault freezes timer and blocks beep", terminal_fault_freezes_and_blocks_beep},
        {"input filter to countdown under shaking and a deliberate turn", real_filter_through_shaking_and_turn},
        {"screen faces pause, keep counting dark, or remain unbound", non_countdown_faces_follow_configuration},
        {"completed face rearms after a confirmed departure", completed_face_rearms_after_confirmed_departure},
    };
    for (size_t i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        if (!cases[i].run()) { return EXIT_FAILURE; }
        printf("PASS: %s\n", cases[i].name);
    }
    return EXIT_SUCCESS;
}
