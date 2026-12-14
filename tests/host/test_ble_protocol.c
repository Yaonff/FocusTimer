#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "focus_protocol.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #c); return false; } } while (0)
static const focus_record_t initial = {0x12345678u, 9, 2, 120, 1};

static bool exact_wire_format(void)
{
    uint8_t wire[FOCUS_SNAPSHOT_SIZE];
    const uint8_t expected[24] = {0x78,0x56,0x34,0x12,9,0,0,0,2,0,0,0,120,0,0,0,0,0,0,0,1,0,0,0};
    focus_record_encode(&initial, wire);
    CHECK(memcmp(wire, expected, sizeof(wire)) == 0);
    focus_record_t decoded;
    CHECK(focus_record_decode(&decoded, wire, sizeof(wire)));
    CHECK(decoded.completed_seconds == 120 && decoded.completed_count == 1 && decoded.epoch == 9);
    CHECK(!focus_record_decode(&decoded, wire, 23));
    focus_record_t large = initial;
    large.completed_seconds = UINT64_C(0x123456789abcdef0);
    focus_record_encode(&large, wire);
    CHECK(focus_record_decode(&decoded, wire, sizeof(wire)));
    CHECK(decoded.completed_seconds == large.completed_seconds);
    return true;
}

static bool frozen_round_and_receipts(void)
{
    focus_protocol_t p;
    focus_protocol_init(&p, &initial);
    CHECK(focus_protocol_begin(&p, &initial, true));
    CHECK(!focus_protocol_ack(&p, p.snapshot, FOCUS_IDENTITY_SIZE));
    focus_record_t newer;
    CHECK(focus_record_merge(&initial, 600, 1, &newer));
    CHECK(!focus_protocol_begin(&p, &newer, true));
    focus_record_t frozen;
    CHECK(focus_record_decode(&frozen, p.snapshot, sizeof(p.snapshot)));
    CHECK(frozen.completed_seconds == 120 && frozen.revision == 2);
    CHECK(focus_protocol_request_confirmed(&p));
    CHECK(!focus_protocol_request_confirmed(&p));
    CHECK(!focus_protocol_confirm_read(&p));
    uint8_t wrong[FOCUS_IDENTITY_SIZE];
    memcpy(wrong, p.snapshot, sizeof(wrong));
    ++wrong[8];
    CHECK(!focus_protocol_ack(&p, wrong, sizeof(wrong)));
    CHECK(!focus_protocol_ack(&p, p.snapshot, 11));
    CHECK(focus_protocol_ack(&p, p.snapshot, 12));
    CHECK(focus_protocol_ack(&p, p.snapshot, 12));
    CHECK(focus_protocol_confirm_read(&p));
    CHECK(p.phase == FOCUS_SYNC_IDLE);
    CHECK(memcmp(p.confirmation, p.snapshot, 12) == 0);
    CHECK(focus_protocol_confirm_read(&p)); /* Confirmation retry. */
    uint8_t old_identity[FOCUS_IDENTITY_SIZE];
    memcpy(old_identity, p.snapshot, sizeof(old_identity));
    CHECK(focus_protocol_begin(&p, &newer, true));
    CHECK(!focus_protocol_ack(&p, wrong, sizeof(wrong))); /* Request phase. */
    CHECK(focus_protocol_request_confirmed(&p));
    CHECK(!focus_protocol_ack(&p, old_identity, sizeof(old_identity)));
    CHECK(!focus_protocol_ack(&p, NULL, 0));
    return true;
}

static bool disconnect_and_manual_read(void)
{
    focus_protocol_t p;
    focus_protocol_init(&p, &initial);
    CHECK(focus_protocol_begin(&p, &initial, true));
    focus_protocol_disconnect(&p);
    CHECK(p.phase == FOCUS_SYNC_IDLE && !p.ack_received);
    CHECK(!focus_protocol_ack(&p, p.snapshot, 12));
    CHECK(!focus_protocol_confirm_read(&p));
    CHECK(focus_protocol_begin(&p, &initial, false));
    CHECK(p.phase == FOCUS_SYNC_RECEIPT);
    CHECK(focus_protocol_ack(&p, p.snapshot, 12));
    CHECK(focus_protocol_confirm_read(&p));
    focus_protocol_disconnect(&p);
    uint8_t zero[12] = {0};
    CHECK(memcmp(p.confirmation, zero, sizeof(zero)) == 0);
    return true;
}

static bool offline_merge_reboot_and_overflow(void)
{
    focus_record_t result;
    CHECK(focus_record_merge(&initial, 720, 2, &result));
    CHECK(result.completed_seconds == 840 && result.completed_count == 3 && result.revision == 4);
    uint8_t saved[24];
    focus_record_encode(&result, saved);
    focus_record_t reboot;
    CHECK(focus_record_decode(&reboot, saved, sizeof(saved)));
    CHECK(focus_record_merge(&reboot, 120, 1, &result));
    CHECK(result.epoch == 9 && result.revision == 5 && result.completed_seconds == 960);
    CHECK(!focus_record_merge(&initial, UINT64_MAX, 1, &result));
    CHECK(!focus_record_merge(&initial, 120, UINT32_MAX, &result));
    return true;
}

int main(void)
{
    const struct { const char *name; bool (*run)(void); } cases[] = {
        {"Android 0.3 exact 24-byte little-endian format and 64-bit seconds", exact_wire_format},
        {"frozen two-indication round, invalid ACK and duplicate receipt", frozen_round_and_receipts},
        {"disconnect cleanup, reconnect and manual read/ACK/confirm", disconnect_and_manual_read},
        {"offline coalescing, reboot continuity and overflow rejection", offline_merge_reboot_and_overflow},
    };
    for (size_t i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        if (!cases[i].run()) { return EXIT_FAILURE; }
        printf("PASS: %s\n", cases[i].name);
    }
    return EXIT_SUCCESS;
}
