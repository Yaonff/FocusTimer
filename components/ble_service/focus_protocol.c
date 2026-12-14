#include "focus_protocol.h"
#include <string.h>

void focus_protocol_init(focus_protocol_t *protocol, const focus_record_t *record)
{
    *protocol = (focus_protocol_t) {0};
    focus_record_encode(record, protocol->snapshot);
}

bool focus_protocol_begin(focus_protocol_t *protocol, const focus_record_t *record, bool push)
{
    if (protocol->phase != FOCUS_SYNC_IDLE) { return false; }
    focus_record_encode(record, protocol->snapshot);
    memset(protocol->confirmation, 0, sizeof(protocol->confirmation));
    protocol->ack_received = false;
    protocol->issued = true;
    protocol->phase = push ? FOCUS_SYNC_REQUEST : FOCUS_SYNC_RECEIPT;
    return true;
}

bool focus_protocol_request_confirmed(focus_protocol_t *protocol)
{
    if (protocol->phase != FOCUS_SYNC_REQUEST) { return false; }
    protocol->phase = FOCUS_SYNC_RECEIPT;
    return true;
}

bool focus_protocol_ack(focus_protocol_t *protocol, const uint8_t *bytes, size_t length)
{
    if (!protocol->issued || bytes == NULL || length != FOCUS_IDENTITY_SIZE ||
        protocol->phase == FOCUS_SYNC_REQUEST ||
        memcmp(bytes, protocol->snapshot, FOCUS_IDENTITY_SIZE) != 0) { return false; }
    memcpy(protocol->confirmation, bytes, FOCUS_IDENTITY_SIZE);
    protocol->ack_received = true;
    return true;
}

bool focus_protocol_confirm_read(focus_protocol_t *protocol)
{
    if (!protocol->ack_received) { return false; }
    protocol->phase = FOCUS_SYNC_IDLE;
    return true;
}

void focus_protocol_disconnect(focus_protocol_t *protocol)
{
    protocol->phase = FOCUS_SYNC_IDLE;
    protocol->ack_received = false;
    protocol->issued = false;
    memset(protocol->confirmation, 0, sizeof(protocol->confirmation));
}
