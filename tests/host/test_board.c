#include <stdio.h>
#include <string.h>
#include "board.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "line %d: %s\n", __LINE__, #c); return 1; } } while (0)

int main(void)
{
    const board_config_t *board = board_get_config();
    CHECK(strcmp(board->name, "ESP32-S3-DEV-KIT-N8R8-M") == 0);
    CHECK(strcmp(board->accelerometer_model, "SC7A20H") == 0);
    CHECK(board->accelerometer_i2c_address == 0x19);
    CHECK(board_pins_are_valid());
    CHECK(board->accelerometer_sda_gpio == 5 && board->accelerometer_scl_gpio == 4);
    CHECK(board->accelerometer_int1_gpio == 6 && board->buzzer_gpio == 15);
    CHECK(board->lcd_power_en_gpio == 8 && board->lcd_backlight_gpio == 9);
    CHECK(board->battery_adc_gpio == 1 && board->mode_key_gpio == 2);
    CHECK(board->charge_active_gpio == 17 && board->charge_done_gpio == 18);
    CHECK(board->debug_tx_gpio == 47 && board->debug_rx_gpio == 48);
    CHECK(board->touch_int_gpio == 7);
    CHECK(board->extension_gpio[0] == 16 && board->extension_gpio[1] == 21);
    CHECK(board->extension_gpio[2] == 39 && board->extension_gpio[3] == 40);
    puts("PASS N8R8 PCB v2 profile, SC7A20H address, touch and expansion pins");
    const int reserved[] = {-1, 0, 3, 19, 20, 26, 33, 34, 35, 36, 37, 38, 43, 44, 45, 46, 49};
    for (size_t i = 0; i < sizeof(reserved) / sizeof(reserved[0]); ++i) {
        board_config_t edited = *board;
        edited.buzzer_gpio = reserved[i];
        CHECK(!board_config_pins_are_valid(&edited));
    }
    puts("PASS memory/USB/console/strap/RGB pins rejected as outputs");
    board_config_t edited = *board;
    edited.buzzer_gpio = board->accelerometer_sda_gpio;
    CHECK(!board_config_pins_are_valid(&edited));
    edited = *board;
    edited.lcd_power_en_gpio = board->charge_active_gpio;
    CHECK(!board_config_pins_are_valid(&edited));
    CHECK(!board_config_pins_are_valid(NULL));
    puts("PASS collisions include reserved future peripheral inputs");
    edited = *board;
    edited.touch_int_gpio = 38;
    CHECK(!board_config_pins_are_valid(&edited));
    edited.touch_int_gpio = -1;
    CHECK(board_config_pins_are_valid(&edited));
    edited.touch_int_gpio = 36;
    CHECK(!board_config_pins_are_valid(&edited));
    edited = *board;
    edited.buzzer_gpio = 16;
    CHECK(!board_config_pins_are_valid(&edited));
    edited = *board;
    edited.extension_gpio[0] = -1;
    CHECK(board_config_pins_are_valid(&edited));
    puts("PASS stale GPIO38 touch setting rejected; expansion resources checked for collisions");
    edited = *board;
    edited.lcd_backlight_percent = 101;
    CHECK(!board_config_pins_are_valid(&edited));
    edited = *board;
    edited.lcd_backlight_pwm_hz = 10000; /* Old TPS61165 note is wrong for U4. */
    CHECK(!board_config_pins_are_valid(&edited));
    puts("PASS invalid PWM configuration rejected before starting hardware");
    return 0;
}
