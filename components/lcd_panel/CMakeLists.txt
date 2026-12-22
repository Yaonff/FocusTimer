idf_component_register(
    SRCS "lcd_panel.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common
    PRIV_REQUIRES board esp_driver_gpio esp_driver_spi esp_driver_ledc freertos log
)
