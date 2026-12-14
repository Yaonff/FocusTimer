#pragma once
#include "esp_err.h"
#include "focus_record.h"

esp_err_t focus_stats_start(void);
/* Nonblocking latest-value mailbox; caller supplies cumulative totals since boot. */
esp_err_t focus_stats_publish(uint64_t completed_seconds, uint32_t completed_count);
/* Returns only a successfully committed record. Never waits for flash I/O. */
esp_err_t focus_stats_get(focus_record_t *record);
