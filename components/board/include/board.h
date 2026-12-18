#pragma once
#include <stdbool.h>

/* U5: Waveshare ESP32-S3-DEV-KIT-N8R8-M, PCB exported 2026-12-16. */
#define BOARD_FLASH_BYTES (8u * 1024u * 1024u)
#define BOARD_PSRAM_BYTES (8u * 1024u * 1024u)
#define BOARD_TOUCH_I2C_ADDRESS 0x40u
#define BOARD_BATTERY_DIVIDER_NUMERATOR 3u
#define BOARD_BATTERY_DIVIDER_DENOMINATOR 1u

typedef struct{
    const char *name;
    const char *module;
    const char *accelerometer_model;
    int accelerometer_sda_gpio;
    int accelerometer_scl_gpio;
    int accelerometer_int1_gpio;
    int lcd_cs_gpio;
    int lcd_mosi_gpio;
    int lcd_sclk_gpio;
    int lcd_dc_gpio;
    int lcd_rst_gpio;
    int lcd_power_en_gpio;      /* TPS22919 ON, active high. */
    int lcd_backlight_gpio;     /* Boost driver EN/PWM, active high. */
    int lcd_backlight_pwm_hz;
    int lcd_backlight_percent;
    int lcd_clock_hz;
    bool lcd_swap_red_blue;
    int buzzer_gpio;
    /* PCB resources reserved for future services; not configured as outputs. */
    int mode_key_gpio;          /* KEY_MODE_N, active low. */
    int charge_active_gpio;     /* CHG_N, open drain, active low. */
    int charge_done_gpio;       /* CHG_DONE_N, open drain, active low. */
    int battery_adc_gpio;       /* BAT_ADC: ADC1_CH0, 200k/100k divider. */
    int touch_int_gpio;         /* TOUCH_INT_N; GPIO38 also feeds onboard RGB DIN. */
    int debug_tx_gpio;          /* H6 DBG_TX; independent of UART0 console. */
    int debug_rx_gpio;
}board_config_t;
const board_config_t *board_get_config(void);
bool board_config_pins_are_valid(const board_config_t *config);
bool board_pins_are_valid(void);
