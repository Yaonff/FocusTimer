#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "focus_stats.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #c); exit(EXIT_FAILURE); } } while (0)
static uint8_t flash_record[24], pending_record[24];
static bool has_record, has_legacy;
static uint32_t legacy_epoch;
static unsigned commits, fail_commits, empty_budget;
static bool check_uncommitted;
static focus_record_t before_retry;
static TaskFunction_t worker;
static jmp_buf stopped;

esp_err_t nvs_flash_init(void) { return ESP_OK; }
esp_err_t esp_efuse_mac_get_default(uint8_t *mac)
{
    const uint8_t value[6] = {1, 2, 3, 4, 5, 6};
    memcpy(mac, value, sizeof(value));
    return ESP_OK;
}
esp_err_t nvs_open(const char *name, int mode, nvs_handle_t *handle)
{
    (void)mode;
    if (strcmp(name, "focus_demo") == 0) {
        if (!has_legacy) { return ESP_ERR_NVS_NOT_FOUND; }
        *handle = 2;
    } else { CHECK(strcmp(name, "focus_stats") == 0); *handle = 1; }
    return ESP_OK;
}
void nvs_close(nvs_handle_t handle) { (void)handle; }
esp_err_t nvs_get_u32(nvs_handle_t handle, const char *key, uint32_t *value)
{
    CHECK(handle == 2 && strcmp(key, "epoch") == 0);
    *value = legacy_epoch;
    return ESP_OK;
}
esp_err_t nvs_get_blob(nvs_handle_t handle, const char *key, void *value, size_t *length)
{
    CHECK(handle == 1 && strcmp(key, "record_v1") == 0);
    if (!has_record) { return ESP_ERR_NVS_NOT_FOUND; }
    CHECK(*length == sizeof(flash_record));
    memcpy(value, flash_record, *length);
    return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t handle, const char *key, const void *value, size_t length)
{
    CHECK(handle == 1 && strcmp(key, "record_v1") == 0 && length == sizeof(pending_record));
    memcpy(pending_record, value, length);
    return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t handle)
{
    CHECK(handle == 1);
    ++commits;
    if (fail_commits != 0) { --fail_commits; return ESP_FAIL; }
    memcpy(flash_record, pending_record, sizeof(flash_record));
    has_record = true;
    return ESP_OK;
}
SemaphoreHandle_t xSemaphoreCreateMutex(void) { return malloc(1); }
BaseType_t xSemaphoreTake(SemaphoreHandle_t lock, TickType_t wait)
{ CHECK(lock != NULL); (void)wait; return pdTRUE; }
BaseType_t xSemaphoreGive(SemaphoreHandle_t lock) { CHECK(lock != NULL); return pdTRUE; }
void vSemaphoreDelete(SemaphoreHandle_t lock) { free(lock); }
BaseType_t xTaskCreate(TaskFunction_t function, const char *name, uint32_t stack_size,
                       void *argument, UBaseType_t priority, TaskHandle_t *handle)
{
    (void)stack_size; (void)argument; (void)priority;
    CHECK(strcmp(name, "focus_stats") == 0);
    worker = function;
    *handle = (void *)1;
    return pdPASS;
}

static void receive_hook(QueueHandle_t queue, TickType_t wait)
{
    if (uxQueueMessagesWaiting(queue) != 0) { return; }
    if (empty_budget != 0) {
        --empty_budget;
        CHECK(wait != portMAX_DELAY);
        if (check_uncommitted) {
            focus_record_t current;
            CHECK(focus_stats_get(&current) == ESP_OK);
            CHECK(current.revision == before_retry.revision);
            CHECK(current.completed_count == before_retry.completed_count);
            check_uncommitted = false;
        }
        return;
    }
    longjmp(stopped, 1);
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    const bool restore = strcmp(argv[1], "restore") == 0;
    const bool migration = strcmp(argv[1], "migration") == 0;
    const bool retry = strcmp(argv[1], "retry") == 0;
    const bool corrupt = strcmp(argv[1], "corrupt") == 0;
    uint32_t device = UINT32_C(2166136261);
    for (uint8_t i = 1; i <= 6; ++i) { device = (device ^ i) * UINT32_C(16777619); }
    if (restore || corrupt) {
        const focus_record_t stored = {device, 7, 12, 900, 3};
        focus_record_encode(&stored, flash_record);
        has_record = true;
        if (corrupt) { memset(flash_record, 0, 4); }
    }
    if (migration) { has_legacy = true; legacy_epoch = 41; }
    CHECK(focus_stats_get(NULL) == ESP_ERR_INVALID_ARG);
    CHECK(focus_stats_publish(120, 1) == ESP_ERR_INVALID_STATE);
    if (corrupt) {
        CHECK(focus_stats_start() == ESP_ERR_INVALID_STATE);
        CHECK(commits == 0); /* No silent erase/replacement of bad data. */
        puts("PASS: corrupt persistent record fails without erasing NVS");
        return EXIT_SUCCESS;
    }
    CHECK(focus_stats_start() == ESP_OK);
    CHECK(focus_stats_start() == ESP_ERR_INVALID_STATE);
    focus_record_t base;
    CHECK(focus_stats_get(&base) == ESP_OK);
    CHECK(base.epoch == (restore ? 7u : migration ? 42u : 1u));
    CHECK(base.revision == (restore ? 12u : 1u));
    CHECK(base.completed_count == (restore ? 3u : 0u));
    CHECK(commits == (restore ? 0u : 1u));
    /* Latest-value overwrite retains two offline completions rather than losing one. */
    CHECK(focus_stats_publish(120, 1) == ESP_OK);
    CHECK(focus_stats_publish(720, 2) == ESP_OK);
    before_retry = base;
    if (retry) { fail_commits = 1; empty_budget = 1; check_uncommitted = true; }
    host_set_receive_hook(receive_hook);
    if (setjmp(stopped) == 0) { worker(NULL); }
    focus_record_t saved, decoded;
    CHECK(focus_stats_get(&saved) == ESP_OK);
    CHECK(saved.epoch == base.epoch && saved.revision == base.revision + 2);
    CHECK(saved.completed_seconds == base.completed_seconds + 720);
    CHECK(saved.completed_count == base.completed_count + 2);
    CHECK(focus_record_decode(&decoded, flash_record, sizeof(flash_record)));
    CHECK(decoded.revision == saved.revision && decoded.completed_seconds == saved.completed_seconds);
    CHECK(!check_uncommitted);
    printf("PASS: statistics %s, mailbox coalescing, committed snapshots and persistence\n", argv[1]);
    return EXIT_SUCCESS;
}
