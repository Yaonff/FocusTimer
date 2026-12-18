#pragma once
#include <stdbool.h>
#include "app_view.h"
#include "esp_err.h"

typedef struct {
    app_view_t drawn;
    bool full_refresh;
    bool backlight_on;
} display_renderer_t;

void display_renderer_init(display_renderer_t *renderer);
esp_err_t display_renderer_show(display_renderer_t *renderer, const app_view_t *view,
                                 unsigned brightness);
