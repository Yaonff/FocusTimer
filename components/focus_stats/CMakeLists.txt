idf_component_register(
    SRCS "focus_stats.c" "focus_record.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common
    PRIV_REQUIRES nvs_flash esp_hw_support freertos log
)
