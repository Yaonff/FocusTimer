#pragma once
#include <stdbool.h>
#include "app_view.h"
#include "esp_err.h"

/* Single display-task owner. The renderer uses fixed-size RGB565 buffers. */
esp_err_t timer_ui_render(const app_view_t *view, const app_view_t *previous,
                           bool first);
