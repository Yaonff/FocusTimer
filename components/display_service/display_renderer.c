#include "display_renderer.h"
#include <stddef.h>
#include "lcd_panel.h"
#include "timer_ui.h"

void display_renderer_init(display_renderer_t *renderer)
{
    *renderer = (display_renderer_t) {.full_refresh = true};
}

esp_err_t display_renderer_show(display_renderer_t *renderer, const app_view_t *view,
                                 unsigned brightness)
{
    if (renderer == NULL || view == NULL || brightness > 100) { return ESP_ERR_INVALID_ARG; }
    if (view->screen_off) {
        if (renderer->backlight_on) {
            const esp_err_t err = lcd_panel_set_backlight_percent(0);
            if (err != ESP_OK) { return err; }
        }
        renderer->backlight_on = false;
        renderer->full_refresh = true;
        return ESP_OK; /* Keep consuming snapshots; no pixel/SPI traffic. */
    }
    esp_err_t err = timer_ui_render(view, &renderer->drawn, renderer->full_refresh);
    if (err != ESP_OK) { return err; }
    if (!renderer->backlight_on) {
        err = lcd_panel_set_backlight_percent(brightness);
        if (err != ESP_OK) { return err; }
        renderer->backlight_on = true;
    }
    renderer->drawn = *view;
    renderer->full_refresh = false;
    return ESP_OK;
}
