#pragma once
#include <stdint.h>
#include <stdlib.h>
typedef int32_t esp_err_t;
#define ESP_OK 0
#define ESP_FAIL (-1)
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERR_INVALID_ARG 0x102
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_TIMEOUT 0x107
#define ESP_ERR_INVALID_RESPONSE 0x108
#define ESP_ERR_NOT_FINISHED 0x10C
#define ESP_ERROR_CHECK(expression) do { if ((expression) != ESP_OK) { abort(); } } while (0)
static inline const char *esp_err_to_name(esp_err_t err) { (void)err; return "host error"; }
