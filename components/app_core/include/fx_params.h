#pragma once

typedef enum {
    PARAM_INPUT_GAIN = 0,
    PARAM_DRIVE,
    PARAM_TONE,
    PARAM_LEVEL,
    PARAM_CLIP_MODE,
    PARAM_CAB_ENABLE,
    PARAM_PRE_HPF,
    PARAM_POST_LPF,
    PARAM_LIMITER_ENABLE,
    PARAM_NOISE_GATE_ENABLE,
    PARAM_GATE_THRESHOLD,
    PARAM_TREMOLO_RATE,
    PARAM_TREMOLO_DEPTH,
    PARAM_CHORUS_ENABLE,
    PARAM_CHORUS_RATE,
    PARAM_CHORUS_DEPTH,
    PARAM_CHORUS_MIX,
    PARAM_FLANGER_ENABLE,
    PARAM_FLANGER_RATE,
    PARAM_FLANGER_DEPTH,
    PARAM_FLANGER_FEEDBACK,
    PARAM_FLANGER_MIX,
    PARAM_VIBRATO_ENABLE,
    PARAM_VIBRATO_RATE,
    PARAM_VIBRATO_DEPTH,
    PARAM_DELAY_TIME,
    PARAM_DELAY_FEEDBACK,
    PARAM_DELAY_MIX,
    PARAM_BPM,
    PARAM_DELAY_SYNC,
    PARAM_DELAY_DIVISION,
    PARAM_OUTPUT_LEVEL,
    PARAM_COUNT
} fx_param_id_t;

#define FX_PARAM_INPUT_GAIN PARAM_INPUT_GAIN
#define FX_PARAM_DRIVE PARAM_DRIVE
#define FX_PARAM_TONE PARAM_TONE
#define FX_PARAM_LEVEL PARAM_LEVEL
#define FX_PARAM_CLIP_MODE PARAM_CLIP_MODE
#define FX_PARAM_CAB_ENABLE PARAM_CAB_ENABLE
#define FX_PARAM_PRE_HPF PARAM_PRE_HPF
#define FX_PARAM_POST_LPF PARAM_POST_LPF
#define FX_PARAM_LIMITER_ENABLE PARAM_LIMITER_ENABLE
#define FX_PARAM_NOISE_GATE_ENABLE PARAM_NOISE_GATE_ENABLE

#define PARAM_DRIVE_GAIN PARAM_DRIVE
#define PARAM_CLIP_THRESHOLD PARAM_CLIP_MODE
#define PARAM_TONE_CUTOFF PARAM_TONE

typedef enum {
    FX_PARAM_GROUP_INPUT = 0,
    FX_PARAM_GROUP_GATE,
    FX_PARAM_GROUP_DISTORTION,
    FX_PARAM_GROUP_CAB,
    FX_PARAM_GROUP_MOD,
    FX_PARAM_GROUP_DELAY,
    FX_PARAM_GROUP_TOOLS,
    FX_PARAM_GROUP_OUTPUT,
    FX_PARAM_GROUP_COUNT,
    FX_PARAM_GROUP_DRIVE = FX_PARAM_GROUP_DISTORTION,
    FX_PARAM_GROUP_TONE = FX_PARAM_GROUP_DISTORTION,
    FX_PARAM_GROUP_COMPRESSOR = FX_PARAM_GROUP_GATE
} fx_param_group_t;

typedef struct {
    fx_param_id_t id;
    const char *name;
    float min_value;
    float max_value;
    float step;
    float default_value;
    const char *unit;
} fx_param_desc_t;

static inline const char *fx_param_group_name(fx_param_group_t group)
{
    static const char *names[FX_PARAM_GROUP_COUNT] = {
        "Input", "Gate", "Distortion", "Cab", "Mod", "Delay", "Tools", "Output"
    };
    if (group < 0 || group >= FX_PARAM_GROUP_COUNT) {
        return names[0];
    }
    return names[group];
}

static inline fx_param_group_t fx_param_get_group(fx_param_id_t param)
{
    switch (param) {
    case PARAM_INPUT_GAIN:
    case PARAM_PRE_HPF:
        return FX_PARAM_GROUP_INPUT;
    case PARAM_NOISE_GATE_ENABLE:
    case PARAM_GATE_THRESHOLD:
        return FX_PARAM_GROUP_GATE;
    case PARAM_DRIVE:
    case PARAM_TONE:
    case PARAM_LEVEL:
    case PARAM_CLIP_MODE:
    case PARAM_POST_LPF:
    case PARAM_LIMITER_ENABLE:
        return FX_PARAM_GROUP_DISTORTION;
    case PARAM_CAB_ENABLE:
        return FX_PARAM_GROUP_CAB;
    case PARAM_TREMOLO_RATE:
    case PARAM_TREMOLO_DEPTH:
    case PARAM_CHORUS_ENABLE:
    case PARAM_CHORUS_RATE:
    case PARAM_CHORUS_DEPTH:
    case PARAM_CHORUS_MIX:
    case PARAM_FLANGER_ENABLE:
    case PARAM_FLANGER_RATE:
    case PARAM_FLANGER_DEPTH:
    case PARAM_FLANGER_FEEDBACK:
    case PARAM_FLANGER_MIX:
    case PARAM_VIBRATO_ENABLE:
    case PARAM_VIBRATO_RATE:
    case PARAM_VIBRATO_DEPTH:
        return FX_PARAM_GROUP_MOD;
    case PARAM_DELAY_TIME:
    case PARAM_DELAY_FEEDBACK:
    case PARAM_DELAY_MIX:
    case PARAM_DELAY_SYNC:
    case PARAM_DELAY_DIVISION:
        return FX_PARAM_GROUP_DELAY;
    case PARAM_BPM:
        return FX_PARAM_GROUP_TOOLS;
    case PARAM_OUTPUT_LEVEL:
        return FX_PARAM_GROUP_OUTPUT;
    default:
        return FX_PARAM_GROUP_INPUT;
    }
}

static inline const fx_param_desc_t *fx_param_get_desc(fx_param_id_t param)
{
    static const fx_param_desc_t descs[PARAM_COUNT] = {
        {PARAM_INPUT_GAIN, "Input", -24.0f, 24.0f, 0.5f, 0.0f, "dB"},
        {PARAM_DRIVE, "Drive", 0.0f, 100.0f, 1.0f, 35.0f, ""},
        {PARAM_TONE, "Tone", 0.0f, 100.0f, 1.0f, 55.0f, ""},
        {PARAM_LEVEL, "Level", 0.0f, 100.0f, 1.0f, 65.0f, ""},
        {PARAM_CLIP_MODE, "Mode", 0.0f, 4.0f, 1.0f, 1.0f, ""},
        {PARAM_CAB_ENABLE, "Cab", 0.0f, 1.0f, 1.0f, 1.0f, ""},
        {PARAM_PRE_HPF, "Pre HPF", 60.0f, 200.0f, 5.0f, 120.0f, "Hz"},
        {PARAM_POST_LPF, "Post LPF", 3200.0f, 8000.0f, 100.0f, 5000.0f, "Hz"},
        {PARAM_LIMITER_ENABLE, "Limiter", 0.0f, 1.0f, 1.0f, 1.0f, ""},
        {PARAM_NOISE_GATE_ENABLE, "Gate", 0.0f, 1.0f, 1.0f, 0.0f, ""},
        {PARAM_GATE_THRESHOLD, "Gate Threshold", -80.0f, -20.0f, 1.0f, -50.0f, "dB"},
        {PARAM_TREMOLO_RATE, "Tremolo Rate", 0.5f, 12.0f, 0.1f, 4.0f, "Hz"},
        {PARAM_TREMOLO_DEPTH, "Tremolo Depth", 0.0f, 1.0f, 0.05f, 0.0f, ""},
        {PARAM_CHORUS_ENABLE, "Chorus Enable", 0.0f, 1.0f, 1.0f, 0.0f, ""},
        {PARAM_CHORUS_RATE, "Chorus Rate", 0.1f, 8.0f, 0.1f, 0.8f, "Hz"},
        {PARAM_CHORUS_DEPTH, "Chorus Depth", 0.0f, 10.0f, 0.1f, 4.0f, "ms"},
        {PARAM_CHORUS_MIX, "Chorus Mix", 0.0f, 1.0f, 0.05f, 0.35f, ""},
        {PARAM_FLANGER_ENABLE, "Flanger Enable", 0.0f, 1.0f, 1.0f, 0.0f, ""},
        {PARAM_FLANGER_RATE, "Flanger Rate", 0.05f, 5.0f, 0.05f, 0.25f, "Hz"},
        {PARAM_FLANGER_DEPTH, "Flanger Depth", 0.0f, 5.0f, 0.1f, 1.5f, "ms"},
        {PARAM_FLANGER_FEEDBACK, "Flanger Feedback", -0.85f, 0.85f, 0.05f, 0.4f, ""},
        {PARAM_FLANGER_MIX, "Flanger Mix", 0.0f, 1.0f, 0.05f, 0.5f, ""},
        {PARAM_VIBRATO_ENABLE, "Vibrato Enable", 0.0f, 1.0f, 1.0f, 0.0f, ""},
        {PARAM_VIBRATO_RATE, "Vibrato Rate", 0.5f, 12.0f, 0.1f, 5.0f, "Hz"},
        {PARAM_VIBRATO_DEPTH, "Vibrato Depth", 0.0f, 5.0f, 0.1f, 2.0f, "ms"},
        {PARAM_DELAY_TIME, "Delay Time", 10.0f, 800.0f, 10.0f, 250.0f, "ms"},
        {PARAM_DELAY_FEEDBACK, "Delay Feedback", 0.0f, 0.8f, 0.05f, 0.25f, ""},
        {PARAM_DELAY_MIX, "Delay Mix", 0.0f, 0.8f, 0.05f, 0.0f, ""},
        {PARAM_BPM, "BPM", 30.0f, 240.0f, 1.0f, 120.0f, "BPM"},
        {PARAM_DELAY_SYNC, "Delay Sync", 0.0f, 1.0f, 1.0f, 0.0f, ""},
        {PARAM_DELAY_DIVISION, "Delay Division", 0.25f, 1.0f, 0.25f, 1.0f, "note"},
        {PARAM_OUTPUT_LEVEL, "Output Level", 0.0f, 1.2f, 0.05f, 0.8f, ""},
    };
    if (param < 0 || param >= PARAM_COUNT) {
        return &descs[0];
    }
    return &descs[param];
}
