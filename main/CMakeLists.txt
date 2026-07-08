idf_component_register(
    SRCS "app_main.c"
    INCLUDE_DIRS "."
    REQUIRES
        app_core
        board_config
        board_support
        nvs_flash
        driver
        audio_codec_es8311
        audio_i2s
        dsp_effects
        input_control
        ui
        metronome
        tuner
        voice_prompt
        storage
)
