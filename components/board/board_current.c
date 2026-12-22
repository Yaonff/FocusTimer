#include "board.h"
#include "sdkconfig.h"
#include <stddef.h>
#include "driver/gpio.h"

static const board_config_t s_board={
    .name = "ESP32-S3-DEV-KIT-N8R8-M",
    .module = "ESP32-S3-WROOM-1-N8R8",
    .accelerometer_model = "SC7A20H",
    .accelerometer_i2c_address = BOARD_ACCEL_I2C_ADDRESS,
    .accelerometer_sda_gpio = CONFIG_FOCUS_TIMER_ACCEL_SDA_GPIO,
    .accelerometer_scl_gpio = CONFIG_FOCUS_TIMER_ACCEL_SCL_GPIO,
    .accelerometer_int1_gpio = CONFIG_FOCUS_TIMER_ACCEL_INT1_GPIO,
    .lcd_cs_gpio = CONFIG_FOCUS_TIMER_LCD_CS_GPIO,
    .lcd_mosi_gpio = CONFIG_FOCUS_TIMER_LCD_MOSI_GPIO,
    .lcd_sclk_gpio = CONFIG_FOCUS_TIMER_LCD_SCLK_GPIO,
    .lcd_dc_gpio = CONFIG_FOCUS_TIMER_LCD_DC_GPIO,
    .lcd_rst_gpio = CONFIG_FOCUS_TIMER_LCD_RST_GPIO,
    .lcd_power_en_gpio = CONFIG_FOCUS_TIMER_LCD_POWER_EN_GPIO,
    .lcd_backlight_gpio = CONFIG_FOCUS_TIMER_LCD_BACKLIGHT_GPIO,
    .lcd_backlight_pwm_hz = CONFIG_FOCUS_TIMER_LCD_BACKLIGHT_PWM_HZ,
    .lcd_backlight_percent = CONFIG_FOCUS_TIMER_LCD_BACKLIGHT_PERCENT,
    .lcd_clock_hz = CONFIG_FOCUS_TIMER_LCD_CLOCK_HZ,
#ifdef CONFIG_FOCUS_TIMER_LCD_SWAP_RED_BLUE
    .lcd_swap_red_blue = true,
#else
    .lcd_swap_red_blue = false,
#endif
    .buzzer_gpio = CONFIG_FOCUS_TIMER_BUZZER_GPIO,
    .mode_key_gpio = CONFIG_FOCUS_TIMER_MODE_KEY_GPIO,
    .charge_active_gpio = CONFIG_FOCUS_TIMER_CHARGE_ACTIVE_GPIO,
    .charge_done_gpio = CONFIG_FOCUS_TIMER_CHARGE_DONE_GPIO,
    .battery_adc_gpio = CONFIG_FOCUS_TIMER_BATTERY_ADC_GPIO,
    .touch_int_gpio = CONFIG_FOCUS_TIMER_TOUCH_INT_GPIO,
    .debug_tx_gpio = CONFIG_FOCUS_TIMER_DEBUG_TX_GPIO,
    .debug_rx_gpio = CONFIG_FOCUS_TIMER_DEBUG_RX_GPIO,
    .extension_gpio = {
        CONFIG_FOCUS_TIMER_EXT1_GPIO, CONFIG_FOCUS_TIMER_EXT2_GPIO,
        CONFIG_FOCUS_TIMER_EXT3_GPIO, CONFIG_FOCUS_TIMER_EXT4_GPIO,
    },
};
const board_config_t *board_get_config(void)
{
    return &s_board;
}

static bool pin_is_available(int pin, bool output)
{
    /* Module memory, native USB, UART0 console and boot straps stay reserved. */
    if (pin == 0 || pin == 3 || pin == 19 || pin == 20 ||
        (pin >= 22 && pin <= 37) || pin == 43 || pin == 44 ||
        pin == 45 || pin == 46 || pin == 38) {
        return false;
    }
    return output ? GPIO_IS_VALID_OUTPUT_GPIO(pin) : GPIO_IS_VALID_GPIO(pin);
}

bool board_config_pins_are_valid(const board_config_t *config)
{
    if (config == NULL) { return false; }
    const struct { int pin; bool output; bool optional; } pins[] = {
        {config->accelerometer_sda_gpio, true, false},
        {config->accelerometer_scl_gpio, true, false},
        {config->accelerometer_int1_gpio, false, false},
        {config->lcd_cs_gpio, true, false},
        {config->lcd_mosi_gpio, true, false},
        {config->lcd_sclk_gpio, true, false},
        {config->lcd_dc_gpio, true, false},
        {config->lcd_rst_gpio, true, false},
        {config->lcd_power_en_gpio, true, false},
        {config->lcd_backlight_gpio, true, false},
        {config->buzzer_gpio, true, false},
        {config->mode_key_gpio, false, false},
        {config->charge_active_gpio, false, false},
        {config->charge_done_gpio, false, false},
        {config->battery_adc_gpio, false, false},
        {config->touch_int_gpio, false, true},
        {config->debug_tx_gpio, true, false},
        {config->debug_rx_gpio, false, false},
        {config->extension_gpio[0], true, true},
        {config->extension_gpio[1], true, true},
        {config->extension_gpio[2], true, true},
        {config->extension_gpio[3], true, true},
    };
    for (size_t i = 0; i < sizeof(pins) / sizeof(pins[0]); ++i) {
        if (pins[i].optional && pins[i].pin == -1) { continue; }
        if (!pin_is_available(pins[i].pin, pins[i].output)) { return false; }
        for (size_t j = 0; j < i; ++j) {
            if (pins[i].pin == pins[j].pin) { return false; }
        }
    }
    /* BAT_ADC is wired to ADC1_CH0; moving it needs an ADC channel change too. */
    return config->accelerometer_i2c_address == BOARD_ACCEL_I2C_ADDRESS &&
           config->battery_adc_gpio == 1 &&
           config->lcd_backlight_pwm_hz >= 20000 &&
           config->lcd_backlight_pwm_hz <= 39000 &&
           config->lcd_backlight_percent >= 0 && config->lcd_backlight_percent <= 100;
}

bool board_pins_are_valid(void)
{
    return board_config_pins_are_valid(&s_board);
}
