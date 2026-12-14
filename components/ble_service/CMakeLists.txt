idf_component_register(
    SRCS "ble_service.c" "focus_protocol.c"
    INCLUDE_DIRS "include"
    REQUIRES app_bus esp_common
    PRIV_REQUIRES bt focus_stats freertos log esp_timer
)
