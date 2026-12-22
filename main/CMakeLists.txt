idf_component_register(
    SRCS "app_main.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES
        board
        app_bus
        app_core
        input_service
        display_service
        buzzer_service
        focus_stats
        ble_service
        log
        esp_common
        esp_timer
        esp_psram
        spi_flash
)
