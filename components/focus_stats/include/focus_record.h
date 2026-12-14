#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FOCUS_IDENTITY_SIZE 12
#define FOCUS_SNAPSHOT_SIZE 24

/* Same little-endian wire format as FocusTimerSync Android 0.3. */
typedef struct {
    uint32_t device_id;
    uint32_t epoch;
    uint32_t revision;
    uint64_t completed_seconds;
    uint32_t completed_count;
} focus_record_t;

void focus_record_encode(const focus_record_t *record, uint8_t bytes[FOCUS_SNAPSHOT_SIZE]);
bool focus_record_decode(focus_record_t *record, const uint8_t *bytes, size_t length);
/* Adds boot-local cumulative totals to the immutable record loaded at boot. */
bool focus_record_merge(const focus_record_t *base, uint64_t seconds, uint32_t count,
                        focus_record_t *result);
