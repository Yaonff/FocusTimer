idf_component_register(
    SRCS "app_core.c" "timer_model.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common
    PRIV_REQUIRES app_bus display_service buzzer_service focus_stats ble_service freertos log esp_timer
)
