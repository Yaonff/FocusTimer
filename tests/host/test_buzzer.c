#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include "buzzer_service.h"
#include "driver/gpio.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static TaskFunction_t s_worker;
static jmp_buf s_done;
static uint32_t s_levels[16];
static unsigned s_writes, s_receives, s_delays;
static bool s_fail_task;

esp_err_t gpio_set_level(gpio_num_t pin, uint32_t level)
{
    assert(pin == 15 && s_writes < 16);
    s_levels[s_writes++] = level;
    return ESP_OK;
}
esp_err_t gpio_config(const gpio_config_t *config)
{
    assert(config->pin_bit_mask == (1ULL << 15) && config->mode == GPIO_MODE_OUTPUT);
    assert(s_writes > 0 && s_levels[s_writes - 1] == 0);
    return ESP_OK;
}
BaseType_t xTaskCreate(TaskFunction_t worker, const char *name, uint32_t size,
                       void *arg, UBaseType_t priority, TaskHandle_t *handle)
{
    (void)name; (void)size; (void)arg; (void)priority;
    if (s_fail_task) { s_fail_task = false; return pdFALSE; }
    s_worker = worker; *handle = (void *)1; return pdPASS;
}
void vTaskDelay(TickType_t ticks)
{
    assert(s_levels[s_writes - 1] == 1 && ticks == pdMS_TO_TICKS(150));
    ++s_delays;
}
static void receive_hook(QueueHandle_t queue, TickType_t wait)
{
    (void)queue;
    assert(wait == portMAX_DELAY);
    if (s_receives++ != 0) { longjmp(s_done, 1); }
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    assert(buzzer_service_beep_once() == ESP_ERR_INVALID_STATE);
    if (strcmp(argv[1], "queue-fail") == 0) { host_fail_next_queue_create(); }
    if (strcmp(argv[1], "task-fail") == 0) { s_fail_task = true; }
    if (strcmp(argv[1], "ok") != 0) {
        assert(buzzer_service_start() == ESP_ERR_NO_MEM);
        assert(s_levels[s_writes - 1] == 0 && s_delays == 0);
        printf("PASS buzzer %s leaves MOSFET disabled and permits retry\n", argv[1]);
    }
    assert(buzzer_service_start() == ESP_OK);
    assert(s_levels[s_writes - 1] == 0);
    assert(buzzer_service_start() == ESP_ERR_INVALID_STATE);
    assert(buzzer_service_beep_once() == ESP_OK);
    assert(buzzer_service_beep_once() == ESP_ERR_TIMEOUT);
    host_set_receive_hook(receive_hook);
    if (setjmp(s_done) == 0) { s_worker(NULL); }
    assert(s_levels[s_writes - 2] == 1 && s_levels[s_writes - 1] == 0 && s_delays == 1);
    assert(buzzer_service_beep_once() == ESP_OK);
    puts("PASS buzzer boots LOW, emits one HIGH 150ms pulse, returns LOW; queue-full adds no pulse");
    return 0;
}
