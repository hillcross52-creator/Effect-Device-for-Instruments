idf_component_register(
    SRCS "audio_i2s.c"
    INCLUDE_DIRS "include"
    REQUIRES driver esp_common esp_codec_dev esp_driver_gpio esp_driver_i2s
)
