#pragma once
#include <stdbool.h>
#include "focus_record.h"

typedef enum { FOCUS_SYNC_IDLE, FOCUS_SYNC_REQUEST, FOCUS_SYNC_RECEIPT } focus_sync_phase_t;
typedef struct {
    focus_sync_phase_t phase;
    bool ack_received;
    bool issued;
    uint8_t snapshot[FOCUS_SNAPSHOT_SIZE];
    uint8_t confirmation[FOCUS_IDENTITY_SIZE];
} focus_protocol_t;

void focus_protocol_init(focus_protocol_t *protocol, const focus_record_t *record);
bool focus_protocol_begin(focus_protocol_t *protocol, const focus_record_t *record, bool push);
bool focus_protocol_request_confirmed(focus_protocol_t *protocol);
bool focus_protocol_ack(focus_protocol_t *protocol, const uint8_t *bytes, size_t length);
bool focus_protocol_confirm_read(focus_protocol_t *protocol);
void focus_protocol_disconnect(focus_protocol_t *protocol);
