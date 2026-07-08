idf_component_register(
    SRCS "ui_manager.c" "menu_model.c" "fonts/ui_font_cn_22.c"
    INCLUDE_DIRS "include"
    REQUIRES app_core input_control board_support lvgl esp_common storage
)

