idf_component_register(
    SRCS "buzzer_service.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common
    PRIV_REQUIRES board esp_driver_gpio freertos log
)
