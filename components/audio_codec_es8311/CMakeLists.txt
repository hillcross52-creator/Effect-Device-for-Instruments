idf_component_register(
    SRCS "es8311_codec.c"
    INCLUDE_DIRS "include"
    REQUIRES driver esp_common esp_driver_gpio
)
