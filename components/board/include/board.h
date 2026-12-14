#pragma once
#include <stdbool.h>

typedef struct{
    const char *name;
    const char *accelerometer_model;
    int accelerometer_sda_gpio;
    int accelerometer_scl_gpio;
    int accelerometer_int1_gpio;
    int lcd_cs_gpio;
    int lcd_mosi_gpio;
    int lcd_sclk_gpio;
    int lcd_dc_gpio;
    int lcd_rst_gpio;
    int lcd_clock_hz;
    bool lcd_swap_red_blue;
    int buzzer_gpio;
}board_config_t;
const board_config_t *board_get_config(void);
bool board_pins_are_valid(void);
