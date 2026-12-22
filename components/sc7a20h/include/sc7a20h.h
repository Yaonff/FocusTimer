#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c_master.h"

#define SC7A20H_WHO_AM_I_VALUE 0x11u
#define SC7A20H_VERSION_VALUE 0x28u
#define SC7A20H_DATA_RATE_HZ 100u

typedef struct {
    uint8_t who_am_i;
    uint8_t version;
} sc7a20h_identity_t;

/* Fixed to normal mode, +/-2g, 12-bit. Values are normalized milligravity. */
typedef struct {
    int16_t x_mg;
    int16_t y_mg;
    int16_t z_mg;
} sc7a20h_sample_t;

/* Checks both ID registers; INVALID_RESPONSE rejects other sensor variants. */
esp_err_t sc7a20h_identify(i2c_master_dev_handle_t device, sc7a20h_identity_t *identity);
/* Configure in power-down with INT routes disabled, then call start after the
 * host ISR/task are ready. Setup/start writes are checked by register readback. */
esp_err_t sc7a20h_configure(i2c_master_dev_handle_t device);
esp_err_t sc7a20h_start(i2c_master_dev_handle_t device);
/* Task context only. NOT_FINISHED means no complete new XYZ sample. On any
 * failure the caller's output remains unchanged. Reads all six bytes with
 * I2C subaddress auto-increment and BDU enabled by configure. */
esp_err_t sc7a20h_read_sample(i2c_master_dev_handle_t device, sc7a20h_sample_t *sample);
