idf_component_register(
    SRCS "pedal_control.c"
    INCLUDE_DIRS "include"
    REQUIRES driver esp_timer esp_common esp_driver_gpio
)
