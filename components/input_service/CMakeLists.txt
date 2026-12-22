idf_component_register(
    SRCS "input_service.c" "orientation.c" "input_delivery.c" "input_health.c"
    INCLUDE_DIRS "include"

    REQUIRES app_bus

    PRIV_REQUIRES
        board
        sc7a20h
        esp_driver_i2c
        esp_driver_gpio
        freertos
        log
        esp_common
        esp_timer
)
