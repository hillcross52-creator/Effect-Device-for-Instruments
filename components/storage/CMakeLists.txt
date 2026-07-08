idf_component_register(
    SRCS "preset_storage.c"
    INCLUDE_DIRS "include"
    REQUIRES nvs_flash app_core
)