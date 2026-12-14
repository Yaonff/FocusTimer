#pragma once
#include <stdint.h>
#include "app_types.h"

#define TIMER_SIDE_COUNT 4

/* Provisional assembly mapping, shared by the core and UI. */
static inline int timer_side_from_orientation(orientation_t orientation)
{
    switch (orientation) {
    case ORIENTATION_Y_POS: return 0;
    case ORIENTATION_X_POS: return 1;
    case ORIENTATION_Y_NEG: return 2;
    case ORIENTATION_X_NEG: return 3;
    default: return -1;
    }
}

static inline uint32_t timer_preset_minutes(int side)
{
    static const uint32_t minutes[TIMER_SIDE_COUNT] = {2, 10, 15, 20};
    return side >= 0 && side < TIMER_SIDE_COUNT ? minutes[side] : 0;
}
