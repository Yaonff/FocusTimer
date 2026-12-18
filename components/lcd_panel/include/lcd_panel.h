#pragma once
#include <stdint.h>
#include "esp_err.h"

#define LCD_PANEL_WIDTH 320
#define LCD_PANEL_HEIGHT 320

/* Single owner: only the display worker calls these synchronous functions. */
esp_err_t lcd_panel_init(void);
/* Call after rendering; 0 disables EN/PWM. Not tied to pause orientation. */
esp_err_t lcd_panel_set_backlight_percent(unsigned percent);
esp_err_t lcd_panel_fill_rect(int x, int y, int width, int height, uint16_t rgb565);
esp_err_t lcd_panel_draw_rgb565(int x, int y, int width, int height,
                               const uint16_t *pixels);
