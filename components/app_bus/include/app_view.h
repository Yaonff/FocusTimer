#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "app_types.h"

typedef enum {
    APP_VIEW_WAITING = 0,
    APP_VIEW_RUNNING,
    APP_VIEW_COMPLETED,
    APP_VIEW_INPUT_FAULT,
    APP_VIEW_PAUSED,
} app_view_state_t;

typedef enum {
    APP_BLE_OFF = 0,
    APP_BLE_ADVERTISING,
    APP_BLE_CONNECTED,
    APP_BLE_READY,
    APP_BLE_SYNCED,
    APP_BLE_ERROR,
} app_ble_state_t;

/* Value snapshot; the core owns the deadline, the display owns only pixels. */
typedef struct {
    app_view_state_t state;
    orientation_t orientation;
    int selected_side; /* -1 waiting; 0/1/2/3 = top/right/bottom/left. */
    uint32_t remaining_seconds;
    int fault_reason;
    app_ble_state_t ble_state;
    bool screen_off; /* Backlight off and rendering suspended; timer stays live. */
} app_view_t;
