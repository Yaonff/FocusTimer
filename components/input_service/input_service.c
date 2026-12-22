#include "input_service.h"

#include <stdbool.h>
#include <stdint.h>

#include "app_bus.h"
#include "board.h"
#include "board_i2c.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "input_delivery.h"
#include "input_health.h"
#include "sc7a20h.h"
#include "orientation.h"
#include "timer_config.h"
#include "sdkconfig.h"

#define SENSOR_WAIT_MS 20
#define SENSOR_LOG_MS 1000
#define SENSOR_TEST_AFTER_SAMPLES 100u
#define ORIENTATION_STATE_PERIOD_US 200000LL

static TaskHandle_t s_sensor_task = NULL;

static void sensor_int1_isr(void *arg)
{
    BaseType_t higher_priority_woken = pdFALSE;
    vTaskNotifyGiveFromISR((TaskHandle_t)arg, &higher_priority_woken);
    if (higher_priority_woken == pdTRUE) {
        portYIELD_FROM_ISR();
    }
}

static void stop_sensor_interrupt(void)
{
    ESP_ERROR_CHECK(gpio_intr_disable(
        (gpio_num_t)board_get_config()->accelerometer_int1_gpio));
}

static void report_orientation_state(const orientation_filter_t *filter,
                                     const input_delivery_t *delivery,
                                     int64_t now_us, orientation_state_t *last_attempt,
                                     int64_t *last_attempt_us)
{
    const orientation_state_t state = orientation_filter_get_state(filter);
    const bool changed = state.orientation != last_attempt->orientation ||
                         state.stable_since_us != last_attempt->stable_since_us ||
                         state.disrupted_at_us != last_attempt->disrupted_at_us;
    if (delivery->stopped || uxQueueMessagesWaiting(delivery->pending) != 0 ||
        (!changed && now_us - *last_attempt_us < ORIENTATION_STATE_PERIOD_US)) {
        return;
    }
    const app_event_t event = {
        .type = APP_EVENT_ORIENTATION_STATE,
        .timestamp_us = now_us,
        .data.orientation_state = state,
    };
    *last_attempt = state;
    *last_attempt_us = now_us;
    const esp_err_t err = app_bus_post(&event);
    /* Live state is replaceable; never consume the reliable direction FIFO. */
    if (err != ESP_ERR_TIMEOUT) { ESP_ERROR_CHECK(err); }
}

static void sensor_task(void *arg)
{
    const i2c_master_dev_handle_t sensor = (i2c_master_dev_handle_t)arg;
    input_delivery_t delivery;
    ESP_ERROR_CHECK(input_delivery_init(&delivery));

    /* Startup gate: no reads until configuration and sc7a20h_start finish. */
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

    orientation_filter_t filter;
    orientation_filter_reset(&filter);
    input_health_t health;
    input_health_init(&health, esp_timer_get_time());

    TickType_t last_log = xTaskGetTickCount();
    uint32_t notify_total = 0;
    uint32_t timeout_total = 0;
    uint32_t sample_total = 0;
    orientation_state_t last_state_attempt = {0};
    int64_t last_state_attempt_us = 0;
    ESP_LOGI("SENSOR", "Sampling task started.");

#ifdef CONFIG_INPUT_TEST_DELIVERY_OVERFLOW
    ESP_LOGW("OVERFLOW_TEST", "Holding directions until FIFO overflow. capacity=%u",
             (unsigned int)INPUT_PENDING_CAPACITY);
#elif defined(CONFIG_INPUT_TEST_I2C_FAILURE)
    ESP_LOGW("FAULT_TEST", "I2C error injection enabled after %u samples.",
             (unsigned int)SENSOR_TEST_AFTER_SAMPLES);
#elif defined(CONFIG_INPUT_TEST_NO_DATA)
    ESP_LOGW("FAULT_TEST", "No-data injection enabled after %u samples.",
             (unsigned int)SENSOR_TEST_AFTER_SAMPLES);
#else
    ESP_LOGI("INPUT", "Diagnostic mode: normal operation.");
#endif

    for (;;) {
        bool attempt_delivery = true;
#ifdef CONFIG_INPUT_TEST_DELIVERY_OVERFLOW
        attempt_delivery = delivery.stopped;
#endif
        if (attempt_delivery) {
            ESP_ERROR_CHECK(input_delivery_pump(&delivery));
        }

        /* Stop reading first, drain retained events, then suspend. */
        if (delivery.stopped) {
            if (input_delivery_finished(&delivery)) {
                ESP_LOGE("SENSOR",
                         "Pending delivery finished; task suspended until restart.");
                vTaskSuspend(NULL);
            }
            vTaskDelay(pdMS_TO_TICKS(SENSOR_WAIT_MS));
            continue;
        }

        /* DRDY wakes early; 20ms without a notification triggers a status check. */
        const uint32_t wake_count =
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(SENSOR_WAIT_MS));
        notify_total += wake_count;
        if (wake_count == 0) {
            ++timeout_total;
        }

        sc7a20h_sample_t sample = {0};
        esp_err_t err;
#if defined(CONFIG_INPUT_TEST_I2C_FAILURE)
        err = sample_total >= SENSOR_TEST_AFTER_SAMPLES
                  ? ESP_ERR_TIMEOUT : sc7a20h_read_sample(sensor, &sample);
#elif defined(CONFIG_INPUT_TEST_NO_DATA)
        err = sample_total >= SENSOR_TEST_AFTER_SAMPLES
                  ? ESP_ERR_NOT_FINISHED : sc7a20h_read_sample(sensor, &sample);
#else
        err = sc7a20h_read_sample(sensor, &sample);
#endif
        const int64_t now_us = esp_timer_get_time();

        input_fault_t fault = {0};
        const bool must_stop = input_health_check(&health, err, now_us, &fault);
        if (err != ESP_OK && err != ESP_ERR_NOT_FINISHED) {
            /* Interrupt the pending candidate; retain the confirmed face. */
            orientation_filter_invalidate(&filter);
            ESP_LOGW("SENSOR", "I2C error %u/%u: %s",
                     health.consecutive_errors,
                     (unsigned int)INPUT_MAX_READ_ERRORS, esp_err_to_name(err));
        }
        if (must_stop) {
            input_delivery_stop(&delivery, fault.reason, fault.error_code, now_us);
            orientation_filter_reset(&filter);
            stop_sensor_interrupt();
            ESP_LOGE("SENSOR", "Reading stopped: reason=%d; fault awaiting delivery.",
                     (int)fault.reason);
            continue;
        }
        if (err == ESP_ERR_NOT_FINISHED) {
            orientation_filter_check_timeout(&filter, now_us);
            report_orientation_state(&filter, &delivery, now_us,
                                     &last_state_attempt, &last_state_attempt_us);
            continue;
        }
        if (err != ESP_OK) {
            report_orientation_state(&filter, &delivery, now_us,
                                     &last_state_attempt, &last_state_attempt_us);
            continue;
        }

        ++sample_total;
        /* SC7A20H driver normalizes its 12-bit +/-2g samples into mg. */
        const int32_t x_mg = sample.x_mg;
        const int32_t y_mg = sample.y_mg;
        const int32_t z_mg = sample.z_mg;
        const orientation_t instant =
            orientation_classify_mg(x_mg, y_mg, z_mg);
        if (orientation_filter_update_mg(&filter, x_mg, y_mg, z_mg, now_us)) {
            const orientation_state_t confirmed = orientation_filter_get_state(&filter);
            const esp_err_t send_err =
                input_delivery_confirm_state(&delivery, &confirmed, now_us);
            if (send_err == ESP_ERR_TIMEOUT) {
                /* The helper has already latched the overflow fault. */
                stop_sensor_interrupt();
            } else {
                ESP_ERROR_CHECK(send_err);
            }
        }

        report_orientation_state(&filter, &delivery, now_us,
                                 &last_state_attempt, &last_state_attempt_us);

        /* Successful sampling path: at most one statistics log per second. */
        const TickType_t now = xTaskGetTickCount();
        if ((TickType_t)(now - last_log) >= pdMS_TO_TICKS(SENSOR_LOG_MS)) {
            ESP_LOGI("SENSOR", "SC7A20H mg=(%d,%d,%d) notify=%lu timeout=%lu samples=%lu",
                     (int)sample.x_mg, (int)sample.y_mg, (int)sample.z_mg,
                     (unsigned long)notify_total, (unsigned long)timeout_total,
                     (unsigned long)sample_total);
            ESP_LOGI("ORIENT", "instant=%s(%d) stable=%s(%d) settled=%d mg=(%ld,%ld,%ld)",
                     timer_orientation_name(instant), (int)instant,
                     timer_orientation_name(filter.stable), (int)filter.stable, filter.live_valid,
                     (long)x_mg, (long)y_mg, (long)z_mg);
            last_log = now;
        }
    }
}

void input_service_start(void)
{
    ESP_ERROR_CHECK(s_sensor_task == NULL ? ESP_OK : ESP_ERR_INVALID_STATE);
    const board_config_t *board = board_get_config();
    ESP_ERROR_CHECK(
        GPIO_IS_VALID_GPIO(board->accelerometer_int1_gpio) &&
        board->accelerometer_int1_gpio != board->accelerometer_sda_gpio &&
        board->accelerometer_int1_gpio != board->accelerometer_scl_gpio
            ? ESP_OK : ESP_ERR_INVALID_ARG);
    ESP_ERROR_CHECK(board_i2c_get_bus() != NULL ? ESP_OK : ESP_ERR_INVALID_STATE);

    const i2c_device_config_t sensor_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = board->accelerometer_i2c_address,
        .scl_speed_hz = 100000,
    };
    i2c_master_dev_handle_t sensor = NULL;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(
        board_i2c_get_bus(), &sensor_config, &sensor));
    sc7a20h_identity_t identity = {0};
    const esp_err_t identity_err = sc7a20h_identify(sensor, &identity);
    ESP_LOGI("SENSOR", "SC7A20H I2C=0x%02X WHO_AM_I=0x%02X VERSION=0x%02X",
             (unsigned)board->accelerometer_i2c_address, (unsigned)identity.who_am_i,
             (unsigned)identity.version);
    ESP_ERROR_CHECK(identity_err);
    ESP_ERROR_CHECK(sc7a20h_configure(sensor));

    const gpio_num_t int1_gpio = (gpio_num_t)board->accelerometer_int1_gpio;
    const gpio_config_t int1_config = {
        .pin_bit_mask = 1ULL << int1_gpio,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&int1_config));
    /* Global GPIO ISR service is installed once in the current startup path. */
    ESP_ERROR_CHECK(gpio_install_isr_service(0));

    const BaseType_t created =
        xTaskCreate(sensor_task, "sensor", 4096, sensor, 4, &s_sensor_task);
    ESP_ERROR_CHECK(created == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(gpio_isr_handler_add(int1_gpio, sensor_int1_isr, s_sensor_task));
    ESP_ERROR_CHECK(gpio_set_intr_type(int1_gpio, GPIO_INTR_POSEDGE));
    ESP_ERROR_CHECK(sc7a20h_start(sensor));
    ESP_ERROR_CHECK(gpio_intr_enable(int1_gpio));

    /* Also covers a DRDY line that was already high before interrupt enable. */
    xTaskNotifyGive(s_sensor_task);
}
