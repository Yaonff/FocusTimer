#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "app_types.h"

#define TIMER_SIDE_COUNT 4

/* Software sides: 0/1/2/3 = top/right/bottom/left of the unrotated UI.
 * These are assembly settings, NOT a claim about the physical screen normal.
 * Override a macro here (or through compiler definitions), then rebuild. */
#ifndef TIMER_TOP_ORIENTATION
#define TIMER_TOP_ORIENTATION ORIENTATION_Y_POS
#endif
#ifndef TIMER_RIGHT_ORIENTATION
#define TIMER_RIGHT_ORIENTATION ORIENTATION_X_POS
#endif
#ifndef TIMER_BOTTOM_ORIENTATION
#define TIMER_BOTTOM_ORIENTATION ORIENTATION_Y_NEG
#endif
#ifndef TIMER_LEFT_ORIENTATION
#define TIMER_LEFT_ORIENTATION ORIENTATION_X_NEG
#endif

/* Provisional screen faces for the current X/Y countdown mapping.
 * Up pauses; down keeps the active session running with its display off.
 * The physical up/down labels still require calibration.
 * UNKNOWN disables that individual binding. Neither may be a countdown face. */
#ifndef TIMER_SCREEN_UP_ORIENTATION
#define TIMER_SCREEN_UP_ORIENTATION ORIENTATION_Z_POS
#endif
#ifndef TIMER_SCREEN_DOWN_ORIENTATION
#define TIMER_SCREEN_DOWN_ORIENTATION ORIENTATION_Z_NEG
#endif

#ifndef TIMER_TOP_MINUTES
#define TIMER_TOP_MINUTES 2u
#endif
#ifndef TIMER_RIGHT_MINUTES
#define TIMER_RIGHT_MINUTES 10u
#endif
#ifndef TIMER_BOTTOM_MINUTES
#define TIMER_BOTTOM_MINUTES 15u
#endif
#ifndef TIMER_LEFT_MINUTES
#define TIMER_LEFT_MINUTES 20u
#endif

typedef enum {
    TIMER_FACE_MOTION = 0,
    TIMER_FACE_COUNTDOWN,
    TIMER_FACE_PAUSE,
    TIMER_FACE_SCREEN_OFF,
    TIMER_FACE_IDLE,
} timer_face_role_t;

static inline bool timer_orientation_is_valid(orientation_t orientation)
{
    return orientation >= ORIENTATION_X_POS && orientation <= ORIENTATION_Z_NEG;
}

static inline orientation_t timer_orientation_for_side(int side)
{
    static const orientation_t orientations[TIMER_SIDE_COUNT] = {
        TIMER_TOP_ORIENTATION, TIMER_RIGHT_ORIENTATION,
        TIMER_BOTTOM_ORIENTATION, TIMER_LEFT_ORIENTATION,
    };
    return side >= 0 && side < TIMER_SIDE_COUNT ? orientations[side] : ORIENTATION_UNKNOWN;
}

static inline uint32_t timer_preset_minutes(int side)
{
    static const uint32_t minutes[TIMER_SIDE_COUNT] = {
        TIMER_TOP_MINUTES, TIMER_RIGHT_MINUTES, TIMER_BOTTOM_MINUTES, TIMER_LEFT_MINUTES,
    };
    return side >= 0 && side < TIMER_SIDE_COUNT ? minutes[side] : 0;
}

static inline int timer_side_from_orientation(orientation_t orientation)
{
    if (!timer_orientation_is_valid(orientation)) { return -1; }
    for (int side = 0; side < TIMER_SIDE_COUNT; ++side) {
        if (timer_orientation_for_side(side) == orientation) { return side; }
    }
    return -1;
}

static inline timer_face_role_t timer_role_from_orientation(orientation_t orientation)
{
    if (!timer_orientation_is_valid(orientation)) { return TIMER_FACE_MOTION; }
    if (orientation == TIMER_SCREEN_UP_ORIENTATION) { return TIMER_FACE_PAUSE; }
    if (orientation == TIMER_SCREEN_DOWN_ORIENTATION) { return TIMER_FACE_SCREEN_OFF; }
    return timer_side_from_orientation(orientation) >= 0 ? TIMER_FACE_COUNTDOWN : TIMER_FACE_IDLE;
}

static inline const char *timer_orientation_name(orientation_t orientation)
{
    switch (orientation) {
    case ORIENTATION_X_POS: return "X+";
    case ORIENTATION_X_NEG: return "X-";
    case ORIENTATION_Y_POS: return "Y+";
    case ORIENTATION_Y_NEG: return "Y-";
    case ORIENTATION_Z_POS: return "Z+";
    case ORIENTATION_Z_NEG: return "Z-";
    case ORIENTATION_UNKNOWN: return "UNKNOWN";
    default: return "INVALID";
    }
}

static inline const char *timer_role_name(timer_face_role_t role)
{
    switch (role) {
    case TIMER_FACE_COUNTDOWN: return "COUNTDOWN";
    case TIMER_FACE_PAUSE: return "PAUSE";
    case TIMER_FACE_SCREEN_OFF: return "SCREEN_OFF";
    case TIMER_FACE_IDLE: return "IDLE";
    default: return "MOTION";
    }
}

static inline bool timer_config_is_valid(void)
{
    if (TIMER_SCREEN_UP_ORIENTATION != ORIENTATION_UNKNOWN &&
        !timer_orientation_is_valid(TIMER_SCREEN_UP_ORIENTATION)) { return false; }
    if (TIMER_SCREEN_DOWN_ORIENTATION != ORIENTATION_UNKNOWN &&
        !timer_orientation_is_valid(TIMER_SCREEN_DOWN_ORIENTATION)) { return false; }
    if (TIMER_SCREEN_UP_ORIENTATION != ORIENTATION_UNKNOWN &&
        TIMER_SCREEN_UP_ORIENTATION == TIMER_SCREEN_DOWN_ORIENTATION) { return false; }
    for (int side = 0; side < TIMER_SIDE_COUNT; ++side) {
        const orientation_t orientation = timer_orientation_for_side(side);
        if (!timer_orientation_is_valid(orientation) ||
            orientation == TIMER_SCREEN_UP_ORIENTATION ||
            orientation == TIMER_SCREEN_DOWN_ORIENTATION ||
            timer_preset_minutes(side) == 0 || timer_preset_minutes(side) > 99) { return false; }
        for (int earlier = 0; earlier < side; ++earlier) {
            if (orientation == timer_orientation_for_side(earlier)) { return false; }
        }
    }
    return true;
}
