#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app_bus.h"
#include "app_core.h"
#include "ble_service.h"
#include "buzzer_service.h"
#include "display_service.h"
#include "focus_protocol.h"
#include "focus_stats.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "orientation.h"
#include "timer_config.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #c); exit(EXIT_FAILURE); } } while (0)
typedef struct { int64_t time; int event; orientation_t direction; app_ble_state_t ble; } step_t;
static step_t steps[32];
static size_t step_count, current;
static int64_t now_us;
static int64_t rearm_start_us;
static jmp_buf stopped;
static TaskFunction_t worker;
static app_ble_state_t ble_state;
static app_view_t last_view;
static focus_record_t committed = {17, 5, 1, 0, 0};
static const focus_record_t boot_base = {17, 5, 1, 0, 0};
static unsigned beep_attempts, beeps, publishes, rendered;
static bool saw_paused;

#ifdef HOST_CAPTURE_LOGS
static char serial_log[32768];
static size_t serial_log_length;

void host_capture_log(const char *tag, const char *format, ...)
{
    if (strcmp(tag, "APP_CORE") != 0) { return; }
    va_list arguments;
    va_start(arguments, format);
    const int length = vsnprintf(serial_log + serial_log_length,
                                sizeof(serial_log) - serial_log_length,
                                format, arguments);
    va_end(arguments);
    CHECK(length >= 0 && (size_t)length + 1 < sizeof(serial_log) - serial_log_length);
    serial_log_length += (size_t)length;
    serial_log[serial_log_length++] = '\n';
    serial_log[serial_log_length] = '\0';
}

static unsigned log_count(const char *message)
{
    unsigned count = 0;
    const size_t length = strlen(message);
    for (const char *found = serial_log; (found = strstr(found, message)) != NULL; found += length) {
        ++count;
    }
    return count;
}
#endif

int64_t esp_timer_get_time(void) { return now_us; }
app_ble_state_t ble_service_get_state(void) { return ble_state; }
esp_err_t display_service_show(const app_view_t *view)
{
    if (view->state == APP_VIEW_PAUSED) {
        CHECK(view->remaining_seconds == 110);
        CHECK(publishes == 0 && beeps == 0);
        saw_paused = true;
    }
    last_view = *view;
    ++rendered;
    return ESP_OK;
}
esp_err_t buzzer_service_beep_once(void)
{
    ++beep_attempts;
    if (beep_attempts == 1) { return ESP_ERR_TIMEOUT; }
    ++beeps;
    return ESP_OK;
}
esp_err_t focus_stats_publish(uint64_t seconds, uint32_t count)
{
    ++publishes;
    CHECK((count == 1 && seconds == 120) || (count == 2 && seconds == 240) ||
          (count == 3 && seconds == 840));
    CHECK(focus_record_merge(&boot_base, seconds, count, &committed));
    /* Transport is simulated; exercise the actual protocol and phone receipt path. */
    focus_protocol_t p;
    focus_protocol_init(&p, &committed);
    CHECK(focus_protocol_begin(&p, &committed, true));
    CHECK(focus_protocol_request_confirmed(&p));
    CHECK(focus_protocol_ack(&p, p.snapshot, 12));
    CHECK(focus_protocol_confirm_read(&p));
    focus_record_t phone;
    CHECK(focus_record_decode(&phone, p.snapshot, 24));
    CHECK(phone.completed_seconds == seconds && phone.completed_count == count);
    return ESP_OK;
}
BaseType_t xTaskCreate(TaskFunction_t function, const char *name, uint32_t stack_size,
                       void *argument, UBaseType_t priority, TaskHandle_t *handle)
{
    (void)name; (void)stack_size; (void)argument; (void)priority;
    worker = function; *handle = (void *)1; return pdPASS;
}
static void receive_hook(QueueHandle_t queue, TickType_t wait)
{
    (void)wait;
    CHECK(uxQueueMessagesWaiting(queue) == 0);
    if (current == step_count) { longjmp(stopped, 1); }
    const step_t *step = &steps[current++];
    now_us = step->time;
    ble_state = step->ble;
    if (step->event < 0) { return; }
    app_event_t event = {.type = (app_event_type_t)step->event, .timestamp_us = now_us};
    if (event.type == APP_EVENT_INPUT_FAULT) {
        event.data.input_fault = (input_fault_t) {INPUT_FAULT_I2C, ESP_FAIL};
    } else if (event.type == APP_EVENT_ORIENTATION_STATE) {
        event.data.orientation_state = (orientation_state_t) {
            .orientation = step->direction,
            .stable_since_us = step->direction == ORIENTATION_UNKNOWN ? 0 : now_us,
            .disrupted_at_us = rearm_start_us,
        };
    } else { event.data.orientation = step->direction; }
    CHECK(app_bus_post(&event) == ESP_OK);
}
int main(void)
{
    orientation_filter_t filter;
    orientation_filter_reset(&filter);
    for (int64_t t = 350000; t <= 1350000; t += 10000) {
        orientation_filter_update(&filter, orientation_classify_mg(0, 950, 100), t);
    }
    CHECK(filter.stable == ORIENTATION_Y_POS);
    CHECK(timer_config_is_valid());
    steps[step_count++] = (step_t){1000, APP_EVENT_BOOT, ORIENTATION_UNKNOWN, APP_BLE_ADVERTISING};
    steps[step_count++] = (step_t){1350000, APP_EVENT_ORIENTATION_CONFIRMED, filter.stable, APP_BLE_ADVERTISING};
    steps[step_count++] = (step_t){2000000, -1, ORIENTATION_UNKNOWN, APP_BLE_CONNECTED};
    steps[step_count++] = (step_t){3000000, -1, ORIENTATION_UNKNOWN, APP_BLE_READY};
    steps[step_count++] = (step_t){4000000, APP_EVENT_ORIENTATION_CONFIRMED, ORIENTATION_UNKNOWN, APP_BLE_ADVERTISING};
    /* This first, unfinished attempt must never reach storage or the phone. */
    steps[step_count++] = (step_t){5350000, APP_EVENT_ORIENTATION_CONFIRMED, ORIENTATION_X_POS, APP_BLE_ADVERTISING};
    steps[step_count++] = (step_t){6350000, APP_EVENT_ORIENTATION_CONFIRMED, ORIENTATION_Y_POS, APP_BLE_ADVERTISING};
    int64_t deadline = 6350000 + 120000000LL;
    const bool pause_enabled = TIMER_SCREEN_UP_ORIENTATION != ORIENTATION_UNKNOWN;
    if (pause_enabled) {
        steps[step_count++] = (step_t){16350000, APP_EVENT_ORIENTATION_CONFIRMED,
                                      TIMER_SCREEN_UP_ORIENTATION, APP_BLE_ADVERTISING};
        steps[step_count++] = (step_t){50000000, -1, ORIENTATION_UNKNOWN, APP_BLE_ADVERTISING};
        steps[step_count++] = (step_t){100000000, APP_EVENT_ORIENTATION_CONFIRMED,
                                      TIMER_SCREEN_DOWN_ORIENTATION, APP_BLE_ADVERTISING};
        steps[step_count++] = (step_t){deadline + 1000000, -1, ORIENTATION_UNKNOWN, APP_BLE_READY};
        steps[step_count++] = (step_t){150000000, APP_EVENT_ORIENTATION_CONFIRMED,
                                      ORIENTATION_UNKNOWN, APP_BLE_ADVERTISING};
        steps[step_count++] = (step_t){200000000, APP_EVENT_ORIENTATION_CONFIRMED,
                                      ORIENTATION_Y_POS, APP_BLE_ADVERTISING};
        /* Down resumes immediately at 100s; returning to A keeps that deadline. */
        deadline = 100000000 + 110000000LL;
    }
    steps[step_count++] = (step_t){deadline, -1, ORIENTATION_UNKNOWN, APP_BLE_ADVERTISING};
    steps[step_count++] = (step_t){deadline + 50000, -1, ORIENTATION_UNKNOWN, APP_BLE_ADVERTISING};
    steps[step_count++] = (step_t){deadline + 100000, APP_EVENT_ORIENTATION_CONFIRMED, ORIENTATION_Y_POS, APP_BLE_SYNCED};
    rearm_start_us = deadline + 200000;
    steps[step_count++] = (step_t){deadline + 400000, APP_EVENT_ORIENTATION_STATE,
                                  ORIENTATION_UNKNOWN, APP_BLE_SYNCED};
    const int64_t restart = deadline + 1410000;
    steps[step_count++] = (step_t){restart, APP_EVENT_ORIENTATION_STATE, ORIENTATION_Y_POS, APP_BLE_SYNCED};
    const int64_t restart_end = restart + 120000000;
    steps[step_count++] = (step_t){restart_end, -1, ORIENTATION_UNKNOWN, APP_BLE_SYNCED};
    /* The old motion token cannot rearm another round after this completion. */
    steps[step_count++] = (step_t){restart_end + 100000, APP_EVENT_ORIENTATION_STATE,
                                  ORIENTATION_Y_POS, APP_BLE_SYNCED};
    const int64_t second_start = restart_end + 1000000;
    steps[step_count++] = (step_t){second_start, APP_EVENT_ORIENTATION_CONFIRMED, ORIENTATION_X_POS, APP_BLE_SYNCED};
    steps[step_count++] = (step_t){second_start + 600000000LL, -1, ORIENTATION_UNKNOWN, APP_BLE_SYNCED};
    steps[step_count++] = (step_t){second_start + 600050000LL, APP_EVENT_INPUT_FAULT, ORIENTATION_UNKNOWN, APP_BLE_CONNECTED};
    CHECK(app_bus_init() == ESP_OK);
    host_set_receive_hook(receive_hook);
    CHECK(app_core_start() == ESP_OK);
    if (setjmp(stopped) == 0) { worker(NULL); }
    CHECK(beep_attempts == 4 && beeps == 3 && publishes == 3);
    CHECK(committed.completed_seconds == 840 && committed.completed_count == 3);
    CHECK(last_view.state == APP_VIEW_INPUT_FAULT && last_view.ble_state == APP_BLE_CONNECTED);
    CHECK(rendered >= 7);
    CHECK(saw_paused == pause_enabled);
#ifdef HOST_CAPTURE_LOGS
    CHECK(log_count("START state=RUNNING") == 5);
    CHECK(log_count("SWITCH old-side=") == 2);
    CHECK(log_count("DONE state=DONE") == 3);
    CHECK(log_count("REARM state=DONE") == 1);
    CHECK(log_count("FAULT state=FAULT") == 1);
    /* Completion is visible even before a full alarm queue accepts its retry. */
    const char *first_done = strstr(serial_log, "DONE state=DONE");
    const char *first_alarm = strstr(serial_log, "ALARM side=");
    CHECK(first_done != NULL && first_alarm != NULL && first_done < first_alarm);
    CHECK(strstr(serial_log, "remaining=00:00 screen=ON restart=LOCKED completed=1") != NULL);
    CHECK(strstr(serial_log, "remaining=00:00 screen=ON restart=ARMED completed=1") != NULL);
    CHECK(log_count("PAUSE state=PAUSED") == (pause_enabled ? 1u : 0u));
    CHECK(log_count("RESUME state=RUNNING") == (pause_enabled ? 1u : 0u));
    if (pause_enabled) {
        CHECK(log_count("STATUS state=PAUSED side=0 task=Y+ confirmed=Z+ remaining=01:50 screen=ON") == 2);
        CHECK(strstr(serial_log, "RESUME state=RUNNING side=0 task=Y+ confirmed=Z- remaining=01:50 screen=OFF") != NULL);
        CHECK(strstr(serial_log, "STATUS state=RUNNING side=0 task=Y+ confirmed=Z- remaining=01:23 screen=OFF") != NULL);
    }
    puts("PASS: serial status reflects frozen pause, dark countdown, switches, DONE/rearm and alarm retries");
#endif
    puts("PASS: real input filter -> bus -> core -> display/alarm requests -> cumulative snapshot -> phone ACK");
    printf("PASS: rearm markers, complete-only records, dark running, alarm retry; up=%s down=%s\n",
           timer_orientation_name(TIMER_SCREEN_UP_ORIENTATION),
           timer_orientation_name(TIMER_SCREEN_DOWN_ORIENTATION));
    return EXIT_SUCCESS;
}
