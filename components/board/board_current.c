#include "board.h"
#include "sdkconfig.h"
#include <stddef.h>
#include "driver/gpio.h"

static const board_config_t s_board={
    .name="current_devkit",
    .accelerometer_model = "LIS3DSH",
    .accelerometer_sda_gpio = CONFIG_FOCUS_TIMER_ACCEL_SDA_GPIO,
    .accelerometer_scl_gpio = CONFIG_FOCUS_TIMER_ACCEL_SCL_GPIO,
    .accelerometer_int1_gpio = CONFIG_FOCUS_TIMER_ACCEL_INT1_GPIO,
    .lcd_cs_gpio = CONFIG_FOCUS_TIMER_LCD_CS_GPIO,
    .lcd_mosi_gpio = CONFIG_FOCUS_TIMER_LCD_MOSI_GPIO,
    .lcd_sclk_gpio = CONFIG_FOCUS_TIMER_LCD_SCLK_GPIO,
    .lcd_dc_gpio = CONFIG_FOCUS_TIMER_LCD_DC_GPIO,
    .lcd_rst_gpio = CONFIG_FOCUS_TIMER_LCD_RST_GPIO,
    .lcd_clock_hz = CONFIG_FOCUS_TIMER_LCD_CLOCK_HZ,
#ifdef CONFIG_FOCUS_TIMER_LCD_SWAP_RED_BLUE
    .lcd_swap_red_blue = true,
#else
    .lcd_swap_red_blue = false,
#endif
    .buzzer_gpio = CONFIG_FOCUS_TIMER_BUZZER_GPIO,
};
const board_config_t *board_get_config(void)
{
    return &s_board;
}

bool board_pins_are_valid(void)
{
    const int pins[] = {
        s_board.accelerometer_sda_gpio, s_board.accelerometer_scl_gpio,
        s_board.accelerometer_int1_gpio, s_board.lcd_cs_gpio,
        s_board.lcd_mosi_gpio, s_board.lcd_sclk_gpio, s_board.lcd_dc_gpio,
        s_board.lcd_rst_gpio, s_board.buzzer_gpio,
    };
    for (size_t i = 0; i < sizeof(pins) / sizeof(pins[0]); ++i) {
        if (i == 2 ? !GPIO_IS_VALID_GPIO(pins[i]) :
                     !GPIO_IS_VALID_OUTPUT_GPIO(pins[i])) {
            return false;
        }
        for (size_t j = 0; j < i; ++j) {
            if (pins[i] == pins[j]) { return false; }
        }
    }
    return true;
}
