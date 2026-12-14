#include "board_i2c.h"
#include "board.h"

#include <stdbool.h>
#include <stddef.h>
#include "driver/gpio.h"

static i2c_master_bus_handle_t s_i2c_bus = NULL;

esp_err_t board_i2c_init(void)
{
    if (s_i2c_bus != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    const board_config_t *board = board_get_config();

    if (!GPIO_IS_VALID_OUTPUT_GPIO(board->accelerometer_sda_gpio) ||
        !GPIO_IS_VALID_OUTPUT_GPIO(board->accelerometer_scl_gpio) ||
        board->accelerometer_sda_gpio == board->accelerometer_scl_gpio) {
        return ESP_ERR_INVALID_ARG;
    }

    const i2c_master_bus_config_t config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = (gpio_num_t)board->accelerometer_sda_gpio,
        .scl_io_num = (gpio_num_t)board->accelerometer_scl_gpio,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    return i2c_new_master_bus(&config, &s_i2c_bus);
}

i2c_master_bus_handle_t board_i2c_get_bus(void)
{
    return s_i2c_bus;
}