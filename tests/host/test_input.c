#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "app_bus.h"
#include "input_delivery.h"
#include "input_health.h"
#include "orientation.h"

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition); \
        return false; \
    } \
} while (0)

static app_event_t take_event(void)
{
    app_event_t event = {0};
    if (host_bus_count() == 0 || app_bus_receive(&event) != ESP_OK) {
        fputs("Unexpected empty event bus\n", stderr);
        exit(EXIT_FAILURE);
    }
    return event;
}

static void clear_bus(void)
{
    while (host_bus_count() > 0) { (void)take_event(); }
}

static bool fill_bus(unsigned int count)
{
    for (unsigned int i = 0; i < count; ++i) {
        const app_event_t event = {.type = APP_EVENT_BOOT, .timestamp_us = i};
        CHECK(app_bus_post(&event) == ESP_OK);
    }
    return true;
}

static bool queue_allocation_and_arguments(void)
{
    input_delivery_t delivery;
    CHECK(input_delivery_init(NULL) == ESP_ERR_INVALID_ARG);
    host_fail_next_queue_create();
    CHECK(input_delivery_init(&delivery) == ESP_ERR_NO_MEM);
    CHECK(input_delivery_init(&delivery) == ESP_OK);
    CHECK(input_delivery_confirm(&delivery, ORIENTATION_UNKNOWN, 10) ==
          ESP_ERR_INVALID_ARG);
    CHECK(uxQueueMessagesWaiting(delivery.pending) == 0);
    CHECK(!input_delivery_finished(&delivery));
    vQueueDelete(delivery.pending);
    return true;
}

static bool bus_full_retains_original_event(void)
{
    input_delivery_t delivery;
    CHECK(input_delivery_init(&delivery) == ESP_OK);
    CHECK(fill_bus(8));
    CHECK(input_delivery_confirm(&delivery, ORIENTATION_X_POS, 123456) == ESP_OK);
    for (int i = 0; i < 5; ++i) { CHECK(input_delivery_pump(&delivery) == ESP_OK); }
    CHECK(delivery.orientation_post_timeouts == 5);
    CHECK(uxQueueMessagesWaiting(delivery.pending) == 1);
    (void)take_event();
    CHECK(input_delivery_pump(&delivery) == ESP_OK);
    CHECK(uxQueueMessagesWaiting(delivery.pending) == 0);
    for (int i = 0; i < 7; ++i) { CHECK(take_event().type == APP_EVENT_BOOT); }
    const app_event_t event = take_event();
    CHECK(event.type == APP_EVENT_ORIENTATION_CONFIRMED);
    CHECK(event.data.orientation == ORIENTATION_X_POS);
    CHECK(event.timestamp_us == 123456);
    CHECK(input_delivery_pump(&delivery) == ESP_OK);
    CHECK(host_bus_count() == 0);
    vQueueDelete(delivery.pending);
    return true;
}

static bool multiple_directions_preserve_order(void)
{
    input_delivery_t delivery;
    CHECK(input_delivery_init(&delivery) == ESP_OK);
    CHECK(fill_bus(8));
    for (int i = 1; i <= 4; ++i) {
        CHECK(input_delivery_confirm(&delivery, (orientation_t)i, i * 100) == ESP_OK);
    }
    CHECK(input_delivery_pump(&delivery) == ESP_OK);
    clear_bus();
    for (int i = 1; i <= 4; ++i) { CHECK(input_delivery_pump(&delivery) == ESP_OK); }
    for (int i = 1; i <= 4; ++i) {
        const app_event_t event = take_event();
        CHECK(event.type == APP_EVENT_ORIENTATION_CONFIRMED);
        CHECK(event.data.orientation == (orientation_t)i);
        CHECK(event.timestamp_us == i * 100);
    }
    CHECK(host_bus_count() == 0);
    vQueueDelete(delivery.pending);
    return true;
}

static bool directions_precede_terminal_fault(void)
{
    input_delivery_t delivery;
    CHECK(input_delivery_init(&delivery) == ESP_OK);
    CHECK(input_delivery_confirm(&delivery, ORIENTATION_X_NEG, 100) == ESP_OK);
    CHECK(input_delivery_confirm(&delivery, ORIENTATION_Y_POS, 200) == ESP_OK);
    input_delivery_stop(&delivery, INPUT_FAULT_I2C, ESP_ERR_TIMEOUT, 300);
    CHECK(fill_bus(8));
    CHECK(input_delivery_pump(&delivery) == ESP_OK);
    CHECK(!input_delivery_finished(&delivery));
    clear_bus();
    CHECK(input_delivery_pump(&delivery) == ESP_OK);
    CHECK(input_delivery_pump(&delivery) == ESP_OK);
    CHECK(input_delivery_finished(&delivery));
    CHECK(take_event().timestamp_us == 100);
    CHECK(take_event().timestamp_us == 200);
    const app_event_t fault = take_event();
    CHECK(fault.type == APP_EVENT_INPUT_FAULT);
    CHECK(fault.timestamp_us == 300);
    CHECK(fault.data.input_fault.reason == INPUT_FAULT_I2C);
    CHECK(input_delivery_confirm(&delivery, ORIENTATION_Z_POS, 400) ==
          ESP_ERR_INVALID_STATE);
    for (int i = 0; i < 10; ++i) { CHECK(input_delivery_pump(&delivery) == ESP_OK); }
    CHECK(host_bus_count() == 0);
    vQueueDelete(delivery.pending);
    return true;
}

static bool fault_itself_is_retried_once(void)
{
    input_delivery_t delivery;
    CHECK(input_delivery_init(&delivery) == ESP_OK);
    CHECK(fill_bus(7));
    CHECK(input_delivery_confirm(&delivery, ORIENTATION_Z_NEG, 500) == ESP_OK);
    input_delivery_stop(&delivery, INPUT_FAULT_I2C, ESP_FAIL, 600);
    CHECK(input_delivery_pump(&delivery) == ESP_OK);
    CHECK(uxQueueMessagesWaiting(delivery.pending) == 0);
    CHECK(delivery.fault_pending);
    CHECK(delivery.fault_post_timeouts == 1);
    for (int i = 0; i < 3; ++i) { CHECK(input_delivery_pump(&delivery) == ESP_OK); }
    CHECK(delivery.fault_post_timeouts == 4);
    CHECK(!input_delivery_finished(&delivery));
    (void)take_event();
    CHECK(input_delivery_pump(&delivery) == ESP_OK);
    CHECK(input_delivery_finished(&delivery));
    for (int i = 0; i < 6; ++i) { CHECK(take_event().type == APP_EVENT_BOOT); }
    CHECK(take_event().timestamp_us == 500);
    const app_event_t fault = take_event();
    CHECK(fault.type == APP_EVENT_INPUT_FAULT);
    CHECK(fault.timestamp_us == 600);
    CHECK(fault.data.input_fault.error_code == ESP_FAIL);
    CHECK(input_delivery_pump(&delivery) == ESP_OK);
    CHECK(host_bus_count() == 0);
    vQueueDelete(delivery.pending);
    return true;
}

static bool overflow_keeps_four_then_one_fault(void)
{
    input_delivery_t delivery;
    CHECK(input_delivery_init(&delivery) == ESP_OK);
    for (int i = 1; i <= 4; ++i) {
        CHECK(input_delivery_confirm(&delivery, (orientation_t)i, i * 100) == ESP_OK);
    }
    CHECK(input_delivery_confirm(&delivery, ORIENTATION_Z_POS, 500) == ESP_ERR_TIMEOUT);
    CHECK(delivery.stopped && delivery.fault_pending);
    CHECK(uxQueueMessagesWaiting(delivery.pending) == 4);
    /* A later fault must not overwrite the first fault or its timestamp. */
    input_delivery_stop(&delivery, INPUT_FAULT_I2C, ESP_FAIL, 900);
    for (int i = 0; i < 4; ++i) { CHECK(input_delivery_pump(&delivery) == ESP_OK); }
    CHECK(input_delivery_finished(&delivery));
    for (int i = 1; i <= 4; ++i) {
        const app_event_t event = take_event();
        CHECK(event.data.orientation == (orientation_t)i);
        CHECK(event.timestamp_us == i * 100);
    }
    const app_event_t fault = take_event();
    CHECK(fault.type == APP_EVENT_INPUT_FAULT);
    CHECK(fault.timestamp_us == 500);
    CHECK(fault.data.input_fault.reason == INPUT_FAULT_DELIVERY_OVERFLOW);
    input_delivery_stop(&delivery, INPUT_FAULT_I2C, ESP_FAIL, 1000);
    CHECK(input_delivery_pump(&delivery) == ESP_OK);
    CHECK(host_bus_count() == 0);
    vQueueDelete(delivery.pending);
    return true;
}

static bool i2c_requires_three_consecutive_errors(void)
{
    input_health_t health;
    input_fault_t fault = {0};
    input_health_init(&health, 0);
    CHECK(!input_health_check(&health, ESP_FAIL, 10000, &fault));
    CHECK(!input_health_check(&health, ESP_FAIL, 20000, &fault));
    CHECK(input_health_check(&health, ESP_ERR_TIMEOUT, 30000, &fault));
    CHECK(fault.reason == INPUT_FAULT_I2C);
    CHECK(fault.error_code == ESP_ERR_TIMEOUT);
    return true;
}

static bool fresh_and_no_data_reset_error_streak(void)
{
    input_health_t health;
    input_fault_t fault = {0};
    input_health_init(&health, 0);
    CHECK(!input_health_check(&health, ESP_FAIL, 10000, &fault));
    CHECK(!input_health_check(&health, ESP_OK, 20000, &fault));
    CHECK(health.consecutive_errors == 0);
    CHECK(!input_health_check(&health, ESP_FAIL, 30000, &fault));
    CHECK(!input_health_check(&health, ESP_ERR_NOT_FINISHED, 40000, &fault));
    CHECK(health.consecutive_errors == 0);
    CHECK(!input_health_check(&health, ESP_FAIL, 50000, &fault));
    CHECK(!input_health_check(&health, ESP_FAIL, 60000, &fault));
    CHECK(input_health_check(&health, ESP_FAIL, 70000, &fault));
    return true;
}

static bool no_data_boundary_and_startup_grace(void)
{
    input_health_t health;
    input_fault_t fault = {0};
    input_health_init(&health, 200000);
    CHECK(!input_health_check(&health, ESP_ERR_NOT_FINISHED, 699999, &fault));
    CHECK(input_health_check(&health, ESP_ERR_NOT_FINISHED, 700000, &fault));
    CHECK(fault.reason == INPUT_FAULT_NO_DATA);
    CHECK(fault.error_code == ESP_ERR_TIMEOUT);
    return true;
}

static bool fresh_samples_extend_no_data_deadline(void)
{
    input_health_t health;
    input_fault_t fault = {0};
    input_health_init(&health, 0);
    CHECK(!input_health_check(&health, ESP_OK, 450000, &fault));
    CHECK(!input_health_check(&health, ESP_ERR_NOT_FINISHED, 949999, &fault));
    CHECK(input_health_check(&health, ESP_ERR_NOT_FINISHED, 950000, &fault));
    return true;
}

static bool six_axes_and_motion_rejection(void)
{
    CHECK(orientation_classify_mg(1000, 0, 0) == ORIENTATION_X_POS);
    CHECK(orientation_classify_mg(-1000, 0, 0) == ORIENTATION_X_NEG);
    CHECK(orientation_classify_mg(0, 1000, 0) == ORIENTATION_Y_POS);
    CHECK(orientation_classify_mg(0, -1000, 0) == ORIENTATION_Y_NEG);
    CHECK(orientation_classify_mg(0, 0, 1000) == ORIENTATION_Z_POS);
    CHECK(orientation_classify_mg(0, 0, -1000) == ORIENTATION_Z_NEG);
    CHECK(orientation_classify_mg(0, 0, 0) == ORIENTATION_UNKNOWN);
    CHECK(orientation_classify_mg(710, 710, 0) == ORIENTATION_UNKNOWN);
    CHECK(orientation_classify_mg(1400, 0, 0) == ORIENTATION_UNKNOWN);
    CHECK(orientation_classify_mg(400, 880, 120) == ORIENTATION_Y_POS);
    CHECK(orientation_classify_mg(INT32_MIN, 0, 0) == ORIENTATION_UNKNOWN);
    CHECK(orientation_classify_mg(INT32_MAX, INT32_MAX, INT32_MAX) == ORIENTATION_UNKNOWN);
    return true;
}

static bool confirmation_and_same_face_suppression(void)
{
    orientation_filter_t filter;
    orientation_filter_reset(&filter);
    for (int64_t now = 0; now < ORIENTATION_CONFIRM_US; now += 10000) {
        CHECK(!orientation_filter_update(&filter, ORIENTATION_X_POS, now));
    }
    CHECK(orientation_filter_update(&filter, ORIENTATION_X_POS, ORIENTATION_CONFIRM_US));
    CHECK(filter.confirmed_since_us == ORIENTATION_CONFIRM_US);
    for (int64_t now = ORIENTATION_CONFIRM_US + 10000; now <= 2000000; now += 10000) {
        CHECK(!orientation_filter_update(&filter, ORIENTATION_X_POS, now));
    }
    CHECK(filter.stable == ORIENTATION_X_POS);
    CHECK(filter.confirmed_since_us == ORIENTATION_CONFIRM_US);
    return true;
}

static bool motion_and_sample_gap_require_reconfirmation(void)
{
    orientation_filter_t filter;
    orientation_filter_reset(&filter);
    CHECK(!orientation_filter_update(&filter, ORIENTATION_Y_NEG, 10000));
    CHECK(!orientation_filter_update(&filter, ORIENTATION_Y_NEG, 60000));
    CHECK(filter.candidate_since_us == 10000); /* Exactly 50ms is accepted. */
    CHECK(!orientation_filter_update(&filter, ORIENTATION_Y_NEG, 110001));
    CHECK(filter.candidate_since_us == 110001);
    CHECK(!orientation_filter_update(&filter, ORIENTATION_UNKNOWN, 120000));
    CHECK(filter.stable == ORIENTATION_UNKNOWN);
    CHECK(filter.confirmed_since_us == 0);
    CHECK(!orientation_filter_update(&filter, ORIENTATION_Y_NEG, 130000));
    for (int64_t now = 140000; now < 1130000; now += 10000) {
        CHECK(!orientation_filter_update(&filter, ORIENTATION_Y_NEG, now));
    }
    CHECK(orientation_filter_update(&filter, ORIENTATION_Y_NEG, 1130000));
    orientation_filter_check_timeout(&filter, 1180001);
    CHECK(filter.stable == ORIENTATION_Y_NEG);
    CHECK(!orientation_filter_get_state(&filter).orientation);
    CHECK(filter.disrupted_at_us == 0); /* Missing samples are not motion. */
    CHECK(filter.confirmed_since_us == 1130000);
    CHECK(!orientation_filter_update(&filter, ORIENTATION_UNKNOWN, 1190000));
    CHECK(filter.stable == ORIENTATION_Y_NEG);
    CHECK(!orientation_filter_update(&filter, ORIENTATION_Y_NEG, 1200000));
    CHECK(filter.confirmed_since_us == 1130000);
    for (int64_t now = 1210000; now < 2210000; now += 10000) {
        CHECK(!orientation_filter_update(&filter, ORIENTATION_X_POS, now));
        CHECK(filter.stable == ORIENTATION_Y_NEG);
    }
    CHECK(orientation_filter_update(&filter, ORIENTATION_X_POS, 2210000));
    CHECK(filter.stable == ORIENTATION_X_POS);
    return true;
}

static bool same_label_rotation_is_not_stillness(void)
{
    orientation_filter_t filter;
    orientation_filter_reset(&filter);
    /* Every point is classified Y+, but the gravity vector keeps drifting. */
    for (int i = 0; i <= 200; ++i) {
        const int32_t x = (i % 80) * 5 - 200;
        CHECK(orientation_classify_mg(x, 980, 0) == ORIENTATION_Y_POS);
        CHECK(!orientation_filter_update_mg(&filter, x, 980, 0, 1000000 + i * 10000LL));
    }
    CHECK(!filter.live_valid && filter.stable == ORIENTATION_UNKNOWN);
    for (int64_t t = 3010000; t <= 4010000; t += 10000) {
        (void)orientation_filter_update_mg(&filter, 0, 1000, 0, t);
    }
    CHECK(filter.live_valid && filter.stable == ORIENTATION_Y_POS);
    return true;
}

static bool disruption_and_confirmation_metadata_survive_delivery(void)
{
    input_delivery_t delivery;
    CHECK(input_delivery_init(&delivery) == ESP_OK);
    const orientation_state_t state = {
        .orientation = ORIENTATION_X_POS, .stable_since_us = 3000000,
        .disrupted_at_us = 1000000,
    };
    CHECK(fill_bus(8));
    CHECK(input_delivery_confirm_state(&delivery, &state, 3000000) == ESP_OK);
    CHECK(input_delivery_pump(&delivery) == ESP_OK);
    clear_bus();
    CHECK(input_delivery_pump(&delivery) == ESP_OK);
    const app_event_t event = take_event();
    CHECK(event.data.orientation_state.stable_since_us == 3000000);
    CHECK(event.data.orientation_state.disrupted_at_us == 1000000);
    vQueueDelete(delivery.pending);
    return true;
}

int main(void)
{
    if (app_bus_init() != ESP_OK) { return EXIT_FAILURE; }
    const struct { const char *name; bool (*run)(void); } cases[] = {
        {"queue allocation and arguments", queue_allocation_and_arguments},
        {"bus full retains original event", bus_full_retains_original_event},
        {"multiple directions preserve order", multiple_directions_preserve_order},
        {"directions precede terminal fault", directions_precede_terminal_fault},
        {"fault itself retries without duplication", fault_itself_is_retried_once},
        {"overflow keeps four directions then one fault", overflow_keeps_four_then_one_fault},
        {"three consecutive read errors", i2c_requires_three_consecutive_errors},
        {"read error streak reset", fresh_and_no_data_reset_error_streak},
        {"no-data boundary and startup grace", no_data_boundary_and_startup_grace},
        {"fresh samples extend deadline", fresh_samples_extend_no_data_deadline},
        {"six axes and motion rejection", six_axes_and_motion_rejection},
        {"1s confirmation and no duplicates", confirmation_and_same_face_suppression},
        {"motion/gaps retain selection and restart only pending turns", motion_and_sample_gap_require_reconfirmation},
        {"same direction label during rotation is not a settled pose", same_label_rotation_is_not_stillness},
        {"motion and settlement markers survive a full event bus", disruption_and_confirmation_metadata_survive_delivery},
    };
    const size_t count = sizeof(cases) / sizeof(cases[0]);
    for (size_t i = 0; i < count; ++i) {
        clear_bus();
        if (!cases[i].run()) { return EXIT_FAILURE; }
        printf("PASS: %s\n", cases[i].name);
    }
    printf("%u host input tests passed. GPIO/I2C/real scheduling are not emulated.\n",
           (unsigned int)count);
    return EXIT_SUCCESS;
}
