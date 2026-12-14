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

/* Last confirmed direction, latched across motion. Marker changes on a new face.
 * Report timestamps describe delivery freshness, not continuous stillness. */
typedef struct {
    orientation_t orientation;
    int64_t stable_since_us;
} orientation_state_t;
