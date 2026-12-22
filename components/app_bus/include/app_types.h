#pragma once
#include <stdint.h>

typedef enum {
    ORIENTATION_UNKNOWN = 0,
    ORIENTATION_X_POS = 1,
    ORIENTATION_X_NEG = 2,
    ORIENTATION_Y_POS = 3,
    ORIENTATION_Y_NEG = 4,
    ORIENTATION_Z_POS = 5,
    ORIENTATION_Z_NEG = 6,
} orientation_t;

/* A live, settled pose; UNKNOWN while moving or awaiting confirmation.
 * Confirmations have unique markers, including re-settling the same face.
 * Disruption is latched only from real samples, never from a sampling gap. */
typedef struct {
    orientation_t orientation;
    int64_t stable_since_us;
    int64_t disrupted_at_us; /* Start of the last qualified motion episode. */
} orientation_state_t;
