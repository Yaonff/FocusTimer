idf_component_register(
    SRCS "display_service.c" "timer_ui.c"
    INCLUDE_DIRS "include"
    REQUIRES app_bus esp_common
    PRIV_REQUIRES lcd_panel freertos log
)
