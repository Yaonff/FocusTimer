#include <assert.h>
#include <stdio.h>
#include "display_renderer.h"
#include "timer_ui.h"
#include "lcd_panel.h"

static unsigned s_frames, s_light_calls, s_brightness;
static bool s_full, s_fail;
static app_view_t s_frame;

esp_err_t timer_ui_render(const app_view_t *view, const app_view_t *previous, bool full)
{
    (void)previous;
    if (s_fail) { return ESP_FAIL; }
    if (full) { assert(s_brightness == 0); }
    ++s_frames; s_full = full; s_frame = *view;
    return ESP_OK;
}
esp_err_t lcd_panel_set_backlight_percent(unsigned percent)
{
    if (percent != 0) { assert(s_frames > 0); }
    ++s_light_calls; s_brightness = percent;
    return ESP_OK;
}

int main(void)
{
    display_renderer_t renderer;
    display_renderer_init(&renderer);
    app_view_t view = {.state = APP_VIEW_RUNNING, .selected_side = 0, .remaining_seconds = 100};
    assert(display_renderer_show(&renderer, &view, 30) == ESP_OK);
    assert(s_frames == 1 && s_full && s_brightness == 30);
    view.screen_off = true;
    assert(display_renderer_show(&renderer, &view, 30) == ESP_OK);
    assert(s_frames == 1 && s_brightness == 0);
    for (int i = 0; i < 100; ++i) {
        view.remaining_seconds = (unsigned)(99 - i);
        assert(display_renderer_show(&renderer, &view, 30) == ESP_OK);
    }
    view.state = APP_VIEW_COMPLETED;
    assert(display_renderer_show(&renderer, &view, 30) == ESP_OK);
    assert(s_frames == 1 && s_light_calls == 2);
    puts("PASS: screen-off snapshots and completion never render or repeatedly write PWM");
    view.screen_off = false;
    s_fail = true;
    assert(display_renderer_show(&renderer, &view, 30) == ESP_FAIL);
    assert(s_brightness == 0 && s_frames == 1);
    s_fail = false;
    assert(display_renderer_show(&renderer, &view, 30) == ESP_OK);
    assert(s_full && s_brightness == 30 && s_frame.state == APP_VIEW_COMPLETED);
    puts("PASS: wake renders the latest full frame before enabling backlight; failures stay dark");
    assert(display_renderer_show(&renderer, &view, 101) == ESP_ERR_INVALID_ARG);
    assert(display_renderer_show(NULL, &view, 30) == ESP_ERR_INVALID_ARG);
    return 0;
}
