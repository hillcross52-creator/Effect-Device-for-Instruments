idf_component_register(
    SRCS "fx_command.c" "tap_tempo.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common freertos
)
