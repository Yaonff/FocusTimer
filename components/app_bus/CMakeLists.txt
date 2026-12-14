idf_component_register(
    SRCS "app_bus.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common
    PRIV_REQUIRES freertos
)