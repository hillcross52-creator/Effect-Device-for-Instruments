idf_component_register(
    SRCS "voice_prompt.c"
    INCLUDE_DIRS "include"
    REQUIRES driver app_core board_config esp_common
)
