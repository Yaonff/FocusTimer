#include "focus_record.h"

static void put_le(uint8_t *bytes, uint64_t value, size_t count)
{
    for (size_t i = 0; i < count; ++i) { bytes[i] = (uint8_t)(value >> (8 * i)); }
}

static uint64_t get_le(const uint8_t *bytes, size_t count)
{
    uint64_t value = 0;
    for (size_t i = 0; i < count; ++i) { value |= (uint64_t)bytes[i] << (8 * i); }
    return value;
}

void focus_record_encode(const focus_record_t *record, uint8_t bytes[FOCUS_SNAPSHOT_SIZE])
{
    put_le(bytes, record->device_id, 4);
    put_le(bytes + 4, record->epoch, 4);
    put_le(bytes + 8, record->revision, 4);
    put_le(bytes + 12, record->completed_seconds, 8);
    put_le(bytes + 20, record->completed_count, 4);
}

bool focus_record_decode(focus_record_t *record, const uint8_t *bytes, size_t length)
{
    if (record == NULL || bytes == NULL || length != FOCUS_SNAPSHOT_SIZE) { return false; }
    *record = (focus_record_t) {
        .device_id = (uint32_t)get_le(bytes, 4),
        .epoch = (uint32_t)get_le(bytes + 4, 4),
        .revision = (uint32_t)get_le(bytes + 8, 4),
        .completed_seconds = get_le(bytes + 12, 8),
        .completed_count = (uint32_t)get_le(bytes + 20, 4),
    };
    return record->device_id != 0 && record->epoch != 0 && record->revision != 0;
}

bool focus_record_merge(const focus_record_t *base, uint64_t seconds, uint32_t count,
                        focus_record_t *result)
{
    if (base == NULL || result == NULL || seconds > UINT64_MAX - base->completed_seconds ||
        count > UINT32_MAX - base->completed_count || count > UINT32_MAX - base->revision) {
        return false;
    }
    *result = *base;
    result->completed_seconds += seconds;
    result->completed_count += count;
    result->revision += count;
    return true;
}
