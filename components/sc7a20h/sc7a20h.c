#include "sc7a20h.h"

#include <stddef.h>

/* Silan SC7A20H datasheet v0.7, sections 10.1 and 12.2--12.13/12.37.
 * This is not the LIS3DSH or non-H SC7A20 register configuration. */
enum {
    REG_WHO_AM_I = 0x0F,
    REG_CTRL0 = 0x1F,
    REG_CTRL1 = 0x20,
    REG_CTRL2 = 0x21,
    REG_CTRL3 = 0x22,
    REG_CTRL4 = 0x23,
    REG_CTRL5 = 0x24,
    REG_CTRL6 = 0x25,
    REG_STATUS = 0x27,
    REG_OUT_X_L = 0x28,
    REG_FIFO_CTRL = 0x2E,
    REG_VERSION = 0x70,
    SUBADDRESS_INCREMENT = 0x80,
    STATUS_XYZ_NEW = 0x08,
    CTRL3_INT1_DRDY = 0x10,
    CTRL1_100HZ_NORMAL_XYZ = 0x57,
};

static esp_err_t read_register(i2c_master_dev_handle_t device, uint8_t reg, uint8_t *value)
{
    return i2c_master_transmit_receive(device, &reg, 1, value, 1, 100);
}

static esp_err_t write_checked(i2c_master_dev_handle_t device, uint8_t reg,
                               uint8_t value, uint8_t mask)
{
    const uint8_t command[] = {reg, value};
    esp_err_t err = i2c_master_transmit(device, command, sizeof(command), 100);
    if (err != ESP_OK) { return err; }
    uint8_t actual = 0;
    err = read_register(device, reg, &actual);
    if (err != ESP_OK) { return err; }
    return (actual & mask) == (value & mask) ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}

esp_err_t sc7a20h_identify(i2c_master_dev_handle_t device, sc7a20h_identity_t *identity)
{
    if (device == NULL || identity == NULL) { return ESP_ERR_INVALID_ARG; }
    sc7a20h_identity_t actual = {0};
    esp_err_t err = read_register(device, REG_WHO_AM_I, &actual.who_am_i);
    if (err == ESP_OK) { err = read_register(device, REG_VERSION, &actual.version); }
    if (err != ESP_OK) { return err; }
    *identity = actual;
    return actual.who_am_i == SC7A20H_WHO_AM_I_VALUE &&
           actual.version == SC7A20H_VERSION_VALUE ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}

esp_err_t sc7a20h_configure(i2c_master_dev_handle_t device)
{
    if (device == NULL) { return ESP_ERR_INVALID_ARG; }
    /* No sampling/IRQ until host setup finishes. Preserve gravity by bypassing
     * the high-pass filter. BDU=1, little-endian, FS=2g, self-test off.
     * HR=0 and LPen=0 select normal mode; INT pins are active-high push-pull. */
    const uint8_t settings[][3] = {
        {REG_CTRL1, 0x00, 0xFF}, {REG_CTRL3, 0x00, 0xF7}, {REG_CTRL0, 0x00, 0x73},
        {REG_CTRL2, 0x00, 0x7F}, {REG_CTRL4, 0x80, 0xFF}, {REG_CTRL5, 0x00, 0xEF},
        {REG_CTRL6, 0x00, 0xFF}, {REG_FIFO_CTRL, 0x00, 0xFF},
    };
    for (size_t i = 0; i < sizeof(settings) / sizeof(settings[0]); ++i) {
        const esp_err_t err = write_checked(device, settings[i][0], settings[i][1], settings[i][2]);
        if (err != ESP_OK) { return err; }
    }
    return ESP_OK;
}

esp_err_t sc7a20h_start(i2c_master_dev_handle_t device)
{
    if (device == NULL) { return ESP_ERR_INVALID_ARG; }
    esp_err_t err = write_checked(device, REG_CTRL3, CTRL3_INT1_DRDY, 0xF7);
    if (err == ESP_OK) { err = write_checked(device, REG_CTRL1, CTRL1_100HZ_NORMAL_XYZ, 0xFF); }
    return err;
}

static int16_t decode_mg(uint8_t low, uint8_t high)
{
    const uint16_t word = (uint16_t)low | ((uint16_t)high << 8);
    /* 12-bit two's complement, left-aligned. Avoid shifting negative signed
     * integers. Datasheet example: 0x4000 -> +1024 counts -> exactly +1g. */
    int32_t counts = word >> 4;
    if ((counts & 0x800) != 0) { counts -= 4096; }
    const int32_t scaled = counts * 1000;
    return (int16_t)(scaled >= 0 ? (scaled + 512) / 1024 : -((-scaled + 512) / 1024));
}

esp_err_t sc7a20h_read_sample(i2c_master_dev_handle_t device, sc7a20h_sample_t *sample)
{
    if (device == NULL || sample == NULL) { return ESP_ERR_INVALID_ARG; }
    uint8_t status = 0;
    esp_err_t err = read_register(device, REG_STATUS, &status);
    if (err != ESP_OK) { return err; }
    if ((status & STATUS_XYZ_NEW) == 0) { return ESP_ERR_NOT_FINISHED; }
    const uint8_t start = REG_OUT_X_L | SUBADDRESS_INCREMENT;
    uint8_t bytes[6];
    err = i2c_master_transmit_receive(device, &start, 1, bytes, sizeof(bytes), 100);
    if (err != ESP_OK) { return err; }
    const sc7a20h_sample_t decoded = {
        .x_mg = decode_mg(bytes[0], bytes[1]),
        .y_mg = decode_mg(bytes[2], bytes[3]),
        .z_mg = decode_mg(bytes[4], bytes[5]),
    };
    *sample = decoded;
    return ESP_OK;
}
