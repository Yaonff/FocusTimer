#pragma once
/* Capture application messages in chain tests; ESP-IDF transport stays target-only. */
#ifdef HOST_CAPTURE_LOGS
void host_capture_log(const char *tag, const char *format, ...);
#define ESP_LOGI(tag, ...) host_capture_log(tag, __VA_ARGS__)
#define ESP_LOGW(tag, ...) host_capture_log(tag, __VA_ARGS__)
#define ESP_LOGE(tag, ...) host_capture_log(tag, __VA_ARGS__)
#else
#define ESP_LOGI(tag, ...) ((void)(tag))
#define ESP_LOGW(tag, ...) ((void)(tag))
#define ESP_LOGE(tag, ...) ((void)(tag))
#endif
