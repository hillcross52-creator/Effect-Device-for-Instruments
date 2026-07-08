idf_component_register(
    SRCS "board_support.c"
    INCLUDE_DIRS "include"
    REQUIRES esp32_p4_function_ev_board esp_lvgl_port lvgl esp_codec_dev esp_common
)
