idf_component_register(
    SRCS
        "dsp_common.c"
        "effect_chain.c"
        "effect_biquad.c"
        "effect_cab.c"
        "effect_distortion.c"
        "effect_boost.c"
        "effect_clip.c"
        "effect_tone.c"
        "effect_noise_gate.c"
        "effect_mod_delay.c"
        "effect_tremolo.c"
        "effect_delay.c"
        "fractional_delay.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common app_core storage
)

