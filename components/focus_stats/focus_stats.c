#include "focus_stats.h"

#include <inttypes.h>
#include "esp_log.h"
#include "esp_mac.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

typedef struct { uint64_t seconds; uint32_t count; } boot_totals_t;
static const char *TAG = "FOCUS_STATS";
static QueueHandle_t s_mailbox;
static SemaphoreHandle_t s_lock;
static TaskHandle_t s_task;
static nvs_handle_t s_nvs;
static focus_record_t s_base;
static focus_record_t s_committed;

static esp_err_t save_record(const focus_record_t *record)
{
    uint8_t bytes[FOCUS_SNAPSHOT_SIZE];
    focus_record_encode(record, bytes);
    esp_err_t err = nvs_set_blob(s_nvs, "record_v1", bytes, sizeof(bytes));
    return err == ESP_OK ? nvs_commit(s_nvs) : err;
}

static esp_err_t load_record(void)
{
    uint8_t mac[6];
    esp_err_t err = esp_efuse_mac_get_default(mac);
    if (err != ESP_OK) { return err; }
    uint32_t device_id = UINT32_C(2166136261);
    for (size_t i = 0; i < sizeof(mac); ++i) {
        device_id = (device_id ^ mac[i]) * UINT32_C(16777619);
    }
    if (device_id == 0) { device_id = 1; }
    uint8_t bytes[FOCUS_SNAPSHOT_SIZE];
    size_t length = sizeof(bytes);
    err = nvs_get_blob(s_nvs, "record_v1", bytes, &length);
    if (err == ESP_OK) {
        return focus_record_decode(&s_base, bytes, length) && s_base.device_id == device_id
            ? ESP_OK : ESP_ERR_INVALID_STATE;
    }
    if (err != ESP_ERR_NVS_NOT_FOUND) { return err; }

    /* Move above any old demo epoch once. Reboots then keep this epoch and totals,
     * so the phone never imports the same cumulative history as a new epoch. */
    uint32_t legacy_epoch = 0;
    nvs_handle_t legacy;
    err = nvs_open("focus_demo", NVS_READONLY, &legacy);
    if (err == ESP_OK) {
        err = nvs_get_u32(legacy, "epoch", &legacy_epoch);
        nvs_close(legacy);
    }
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) { return err; }
    if (legacy_epoch == UINT32_MAX) { return ESP_ERR_INVALID_STATE; }
    s_base = (focus_record_t) {
        .device_id = device_id, .epoch = legacy_epoch + 1, .revision = 1,
    };
    return save_record(&s_base);
}

static void stats_task(void *arg)
{
    (void)arg;
    boot_totals_t totals = {0};
    bool pending = false;
    for (;;) {
        boot_totals_t next;
        TickType_t wait = pending ? pdMS_TO_TICKS(1000) : portMAX_DELAY;
        if (xQueueReceive(s_mailbox, &next, wait) == pdTRUE) {
            if (next.count < totals.count || next.seconds < totals.seconds) {
                ESP_LOGW(TAG, "Ignoring regressing boot totals");
                continue;
            }
            totals = next;
            pending = true;
        }
        if (!pending) { continue; }
        focus_record_t record;
        if (!focus_record_merge(&s_base, totals.seconds, totals.count, &record)) {
            ESP_LOGE(TAG, "Statistics overflow; previous committed record retained");
            pending = false;
            continue;
        }
        if (record.revision == s_committed.revision) { pending = false; continue; }
        const esp_err_t err = save_record(&record);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Save failed (%s); retry in 1s", esp_err_to_name(err));
            continue;
        }
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_committed = record;
        xSemaphoreGive(s_lock);
        pending = false;
        ESP_LOGI(TAG, "Committed revision=%" PRIu32 " seconds=%" PRIu64 " count=%" PRIu32,
                 record.revision, record.completed_seconds, record.completed_count);
    }
}

esp_err_t focus_stats_start(void)
{
    if (s_task != NULL) { return ESP_ERR_INVALID_STATE; }
    /* Preserve other modules' NVS data: do not erase the partition on an error. */
    esp_err_t err = nvs_flash_init();
    if (err != ESP_OK) { return err; }
    err = nvs_open("focus_stats", NVS_READWRITE, &s_nvs);
    if (err != ESP_OK) { return err; }
    err = load_record();
    if (err != ESP_OK) { nvs_close(s_nvs); return err; }
    s_committed = s_base;
    s_lock = xSemaphoreCreateMutex();
    s_mailbox = xQueueCreate(1, sizeof(boot_totals_t));
    if (s_lock == NULL || s_mailbox == NULL) { err = ESP_ERR_NO_MEM; }
    else if (xTaskCreate(stats_task, "focus_stats", 3072, NULL, 2, &s_task) != pdPASS) {
        err = ESP_ERR_NO_MEM;
    }
    if (err != ESP_OK) {
        if (s_lock != NULL) { vSemaphoreDelete(s_lock); s_lock = NULL; }
        if (s_mailbox != NULL) { vQueueDelete(s_mailbox); s_mailbox = NULL; }
        nvs_close(s_nvs);
        return err;
    }
    ESP_LOGI(TAG, "Loaded device=%" PRIu32 " epoch=%" PRIu32 " revision=%" PRIu32
             " seconds=%" PRIu64 " count=%" PRIu32, s_base.device_id, s_base.epoch,
             s_base.revision, s_base.completed_seconds, s_base.completed_count);
    return ESP_OK;
}

esp_err_t focus_stats_publish(uint64_t completed_seconds, uint32_t completed_count)
{
    if (s_mailbox == NULL) { return ESP_ERR_INVALID_STATE; }
    const boot_totals_t totals = {.seconds = completed_seconds, .count = completed_count};
    return xQueueOverwrite(s_mailbox, &totals) == pdPASS ? ESP_OK : ESP_FAIL;
}

esp_err_t focus_stats_get(focus_record_t *record)
{
    if (record == NULL) { return ESP_ERR_INVALID_ARG; }
    if (s_lock == NULL) { return ESP_ERR_INVALID_STATE; }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *record = s_committed;
    xSemaphoreGive(s_lock);
    return ESP_OK;
}
