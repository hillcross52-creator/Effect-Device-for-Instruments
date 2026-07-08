idf_component_register(
    SRCS "input_control.c"
    INCLUDE_DIRS "include"
    REQUIRES driver esp_timer board_config esp_common
)
