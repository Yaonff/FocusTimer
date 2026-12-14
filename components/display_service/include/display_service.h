#pragma once
#include "app_view.h"
#include "esp_err.h"

esp_err_t display_service_start(void);
/* Nonblocking, by-value latest-view mailbox. Older unread views are replaced. */
esp_err_t display_service_show(const app_view_t *view);
