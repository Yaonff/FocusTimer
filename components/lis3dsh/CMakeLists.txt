idf_component_register(
    SRCS "lis3dsh.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common esp_driver_i2c
)