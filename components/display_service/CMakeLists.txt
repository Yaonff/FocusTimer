idf_component_register(
    SRCS "display_service.c" "display_renderer.c" "timer_ui.c"
    INCLUDE_DIRS "include"
    REQUIRES app_bus esp_common
    PRIV_REQUIRES board lcd_panel freertos log
)
