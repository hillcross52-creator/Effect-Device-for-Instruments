#include "effect_chain.h"

#include <string.h>
#include "dsp_common.h"
#include "freertos/FreeRTOS.h"

#ifndef APP_ENABLE_NOISE_GATE
#define APP_ENABLE_NOISE_GATE 1
#endif
#ifndef APP_ENABLE_DRIVE
#define APP_ENABLE_DRIVE 1
#endif
#ifndef APP_ENABLE_TONE
#define APP_ENABLE_TONE 1
#endif
#ifndef APP_ENABLE_MOD_DELAY
#define APP_ENABLE_MOD_DELAY 1
#endif
#ifndef APP_ENABLE_TREMOLO
#define APP_ENABLE_TREMOLO 1
#endif
#ifndef APP_ENABLE_DELAY
#define APP_ENABLE_DELAY 1
#endif
#ifndef APP_ENABLE_OUTPUT
#define APP_ENABLE_OUTPUT 1
#endif

#define MOD_DELAY_MAX_MS 40.0f
#define FX_TRANSITION_BYPASS_MS 8.0f
#define FX_TRANSITION_PRESET_MS 30.0f
#define FX_TRANSITION_FALLBACK_SAMPLES 256U

typedef enum {
    FX_TRANSITION_NONE = 0,
    FX_TRANSITION_FADE_OUT,
    FX_TRANSITION_APPLY_PENDING,
    FX_TRANSITION_FADE_IN,
} fx_transition_state_t;

static portMUX_TYPE s_param_mux = portMUX_INITIALIZER_UNLOCKED;

static float effect_chain_process_core(effect_chain_t *chain, float x);
static void effect_chain_start_transition(effect_chain_t *chain, float duration_ms);
static void effect_chain_apply_pending(effect_chain_t *chain);

esp_err_t effect_chain_init(effect_chain_t *chain, float sample_rate)
{
    memset(chain, 0, sizeof(*chain));
    chain->sample_rate = sample_rate;
    chain->bpm = 120.0f;
    chain->transition_gain = 1.0f;
    chain->transition_samples = FX_TRANSITION_FALLBACK_SAMPLES;
    for (int i = 0; i < FX_NODE_COUNT; ++i) {
        chain->node_enabled[i] = true;
        chain->node_bypass[i] = false;
    }
    chain->node_enabled[FX_NODE_COMPRESSOR] = false;
    chain->node_enabled[FX_NODE_GATE] = false;
    effect_noise_gate_init(&chain->gate, sample_rate);
    effect_distortion_init(&chain->distortion, sample_rate);

    esp_err_t err = effect_mod_delay_init(&chain->chorus, sample_rate, MOD_DELAY_MAX_MS);
    if (err != ESP_OK) {
        return err;
    }
    effect_mod_delay_set_type(&chain->chorus, MOD_DELAY_CHORUS);

    err = effect_mod_delay_init(&chain->flanger, sample_rate, MOD_DELAY_MAX_MS);
    if (err != ESP_OK) {
        effect_mod_delay_deinit(&chain->chorus);
        return err;
    }
    effect_mod_delay_set_type(&chain->flanger, MOD_DELAY_FLANGER);

    err = effect_mod_delay_init(&chain->vibrato, sample_rate, MOD_DELAY_MAX_MS);
    if (err != ESP_OK) {
        effect_mod_delay_deinit(&chain->flanger);
        effect_mod_delay_deinit(&chain->chorus);
        return err;
    }
    effect_mod_delay_set_type(&chain->vibrato, MOD_DELAY_VIBRATO);

    effect_tremolo_init(&chain->tremolo, sample_rate);
    err = effect_delay_init(&chain->delay, sample_rate, DELAY_MAX_SECONDS);
    if (err != ESP_OK) {
        effect_mod_delay_deinit(&chain->vibrato);
        effect_mod_delay_deinit(&chain->flanger);
        effect_mod_delay_deinit(&chain->chorus);
        return err;
    }
    effect_boost_init(&chain->output, 0.8f);
    return ESP_OK;
}

void effect_chain_deinit(effect_chain_t *chain)
{
    if (!chain) {
        return;
    }
    effect_delay_deinit(&chain->delay);
    effect_mod_delay_deinit(&chain->vibrato);
    effect_mod_delay_deinit(&chain->flanger);
    effect_mod_delay_deinit(&chain->chorus);
}

void effect_chain_set_bypass(effect_chain_t *chain, bool bypass)
{
    portENTER_CRITICAL(&s_param_mux);
    chain->bypass = bypass;
    portEXIT_CRITICAL(&s_param_mux);
}

static bool effect_chain_node_active(const effect_chain_t *chain, fx_command_node_t node)
{
    return node >= 0 && node < FX_NODE_COUNT && chain->node_enabled[node] && !chain->node_bypass[node];
}

static float effect_chain_process_core(effect_chain_t *chain, float x)
{
    if (chain->bypass) {
        float y = x;
        y = effect_distortion_process_bypass(&chain->distortion, y);
        return dsp_clipf(y, -1.0f, 1.0f);
    }

    float y = x;
#if APP_ENABLE_NOISE_GATE
    if (effect_chain_node_active(chain, FX_NODE_GATE)) {
        y = effect_noise_gate_process_sample(&chain->gate, y);
    }
#endif
#if APP_ENABLE_DRIVE
    if (effect_chain_node_active(chain, FX_NODE_DRIVE)) {
        y = effect_distortion_process(&chain->distortion, y);
    }
#endif
#if APP_ENABLE_MOD_DELAY
    if (effect_chain_node_active(chain, FX_NODE_CHORUS)) {
        y = effect_mod_delay_process_sample(&chain->chorus, y);
    }
    if (effect_chain_node_active(chain, FX_NODE_FLANGER)) {
        y = effect_mod_delay_process_sample(&chain->flanger, y);
    }
    if (effect_chain_node_active(chain, FX_NODE_VIBRATO)) {
        y = effect_mod_delay_process_sample(&chain->vibrato, y);
    }
#endif
#if APP_ENABLE_TREMOLO
    if (effect_chain_node_active(chain, FX_NODE_TREMOLO)) {
        y = effect_tremolo_process_sample(&chain->tremolo, y);
    }
#endif
#if APP_ENABLE_DELAY
    if (effect_chain_node_active(chain, FX_NODE_DELAY)) {
        y = effect_delay_process_sample(&chain->delay, y);
    }
#endif
#if APP_ENABLE_OUTPUT
    if (effect_chain_node_active(chain, FX_NODE_OUTPUT)) {
        y = effect_boost_process_sample(&chain->output, y);
    }
#endif
    return dsp_clipf(y, -1.0f, 1.0f);
}

static void effect_chain_step_transition(effect_chain_t *chain)
{
    if (chain->transition_state == FX_TRANSITION_NONE) {
        chain->transition_gain = 1.0f;
        return;
    }

    uint32_t samples = chain->transition_samples ? chain->transition_samples : FX_TRANSITION_FALLBACK_SAMPLES;
    float pos = (float)chain->transition_count / (float)samples;
    if (pos > 1.0f) {
        pos = 1.0f;
    }

    if (chain->transition_state == FX_TRANSITION_FADE_OUT) {
        chain->transition_gain = 1.0f - pos;
        chain->transition_count++;
        if (chain->transition_count >= samples) {
            chain->transition_gain = 0.0f;
            chain->transition_state = FX_TRANSITION_APPLY_PENDING;
            chain->transition_count = 0;
        }
        return;
    }

    if (chain->transition_state == FX_TRANSITION_APPLY_PENDING) {
        effect_chain_apply_pending(chain);
        chain->transition_state = FX_TRANSITION_FADE_IN;
        chain->transition_count = 0;
        chain->transition_gain = 0.0f;
        return;
    }

    chain->transition_gain = pos;
    chain->transition_count++;
    if (chain->transition_count >= samples) {
        chain->transition_state = FX_TRANSITION_NONE;
        chain->transition_count = 0;
        chain->transition_gain = 1.0f;
    }
}

float effect_chain_process_sample(effect_chain_t *chain, float x)
{
    float y = effect_chain_process_core(chain, x);
    effect_chain_step_transition(chain);
    y *= chain->transition_gain;
    return dsp_clipf(y, -1.0f, 1.0f);
}

void effect_chain_process_block(effect_chain_t *chain, const float *in, float *out, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        out[i] = effect_chain_process_sample(chain, in[i]);
    }
}

esp_err_t effect_chain_set_param(effect_chain_t *chain, fx_param_id_t param, float value)
{
    if (!chain || param < 0 || param >= PARAM_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }

    const fx_param_desc_t *desc = fx_param_get_desc(param);
    value = dsp_clipf(value, desc->min_value, desc->max_value);

    portENTER_CRITICAL(&s_param_mux);
    switch (param) {
    case PARAM_INPUT_GAIN:
        effect_distortion_set_input_gain_db(&chain->distortion, value);
        break;
    case PARAM_DRIVE:
        effect_distortion_set_drive(&chain->distortion, value);
        break;
    case PARAM_TONE:
        effect_distortion_set_tone(&chain->distortion, value);
        break;
    case PARAM_LEVEL:
        effect_distortion_set_level(&chain->distortion, value);
        break;
    case PARAM_CLIP_MODE:
        effect_distortion_set_mode(&chain->distortion, (distortion_mode_t)((int)(value + 0.5f)));
        break;
    case PARAM_CAB_ENABLE:
        effect_distortion_set_cab_enabled(&chain->distortion, value >= 0.5f);
        break;
    case PARAM_PRE_HPF:
        effect_distortion_set_pre_hpf(&chain->distortion, value);
        break;
    case PARAM_POST_LPF:
        effect_distortion_set_post_lpf(&chain->distortion, value);
        break;
    case PARAM_LIMITER_ENABLE:
        effect_distortion_set_limiter_enabled(&chain->distortion, value >= 0.5f);
        break;
    case PARAM_NOISE_GATE_ENABLE:
        chain->node_enabled[FX_NODE_GATE] = value >= 0.5f;
        break;
    case PARAM_GATE_THRESHOLD:
        effect_noise_gate_set_threshold(&chain->gate, dsp_db_to_linear(value));
        break;
    case PARAM_TREMOLO_RATE:
        effect_tremolo_set_rate(&chain->tremolo, value);
        break;
    case PARAM_TREMOLO_DEPTH:
        effect_tremolo_set_depth(&chain->tremolo, value);
        chain->node_enabled[FX_NODE_TREMOLO] = value > 0.001f;
        break;
    case PARAM_CHORUS_ENABLE:
        chain->node_enabled[FX_NODE_CHORUS] = value >= 0.5f;
        effect_mod_delay_set_param(&chain->chorus, param, value);
        break;
    case PARAM_CHORUS_RATE:
    case PARAM_CHORUS_DEPTH:
    case PARAM_CHORUS_MIX:
        effect_mod_delay_set_param(&chain->chorus, param, value);
        break;
    case PARAM_FLANGER_ENABLE:
        chain->node_enabled[FX_NODE_FLANGER] = value >= 0.5f;
        effect_mod_delay_set_param(&chain->flanger, param, value);
        break;
    case PARAM_FLANGER_RATE:
    case PARAM_FLANGER_DEPTH:
    case PARAM_FLANGER_FEEDBACK:
    case PARAM_FLANGER_MIX:
        effect_mod_delay_set_param(&chain->flanger, param, value);
        break;
    case PARAM_VIBRATO_ENABLE:
        chain->node_enabled[FX_NODE_VIBRATO] = value >= 0.5f;
        effect_mod_delay_set_param(&chain->vibrato, param, value);
        break;
    case PARAM_VIBRATO_RATE:
    case PARAM_VIBRATO_DEPTH:
        effect_mod_delay_set_param(&chain->vibrato, param, value);
        break;
    case PARAM_DELAY_TIME:
        effect_delay_set_time_ms(&chain->delay, value);
        break;
    case PARAM_DELAY_FEEDBACK:
        effect_delay_set_feedback(&chain->delay, value);
        break;
    case PARAM_DELAY_MIX:
        effect_delay_set_mix(&chain->delay, value);
        chain->node_enabled[FX_NODE_DELAY] = value > 0.001f;
        break;
    case PARAM_BPM:
        chain->bpm = value;
        effect_delay_set_bpm(&chain->delay, value);
        break;
    case PARAM_DELAY_SYNC:
        effect_delay_set_tempo_sync(&chain->delay, value >= 0.5f);
        break;
    case PARAM_DELAY_DIVISION:
        effect_delay_set_note_division(&chain->delay, value);
        break;
    case PARAM_OUTPUT_LEVEL:
        effect_boost_set_gain(&chain->output, value);
        break;
    default:
        portEXIT_CRITICAL(&s_param_mux);
        return ESP_ERR_INVALID_ARG;
    }
    portEXIT_CRITICAL(&s_param_mux);
    return ESP_OK;
}

float effect_chain_get_param(const effect_chain_t *chain, fx_param_id_t param)
{
    if (!chain || param < 0 || param >= PARAM_COUNT) {
        return 0.0f;
    }

    float value = 0.0f;
    portENTER_CRITICAL(&s_param_mux);
    switch (param) {
    case PARAM_INPUT_GAIN:
        value = effect_distortion_get_input_gain_db(&chain->distortion);
        break;
    case PARAM_DRIVE:
        value = effect_distortion_get_drive(&chain->distortion);
        break;
    case PARAM_TONE:
        value = effect_distortion_get_tone(&chain->distortion);
        break;
    case PARAM_LEVEL:
        value = effect_distortion_get_level(&chain->distortion);
        break;
    case PARAM_CLIP_MODE:
        value = (float)chain->distortion.pending_mode;
        break;
    case PARAM_CAB_ENABLE:
        value = chain->distortion.cab_enable ? 1.0f : 0.0f;
        break;
    case PARAM_PRE_HPF:
        value = chain->distortion.pre_hpf_hz;
        break;
    case PARAM_POST_LPF:
        value = chain->distortion.post_lpf_hz;
        break;
    case PARAM_LIMITER_ENABLE:
        value = chain->distortion.limiter_enable ? 1.0f : 0.0f;
        break;
    case PARAM_NOISE_GATE_ENABLE:
        value = chain->node_enabled[FX_NODE_GATE] ? 1.0f : 0.0f;
        break;
    case PARAM_GATE_THRESHOLD:
        value = dsp_linear_to_db(chain->gate.threshold);
        break;
    case PARAM_TREMOLO_RATE:
        value = chain->tremolo.target_rate_hz;
        break;
    case PARAM_TREMOLO_DEPTH:
        value = chain->tremolo.target_depth;
        break;
    case PARAM_CHORUS_ENABLE:
        value = chain->chorus.enabled ? 1.0f : 0.0f;
        break;
    case PARAM_CHORUS_RATE:
        value = chain->chorus.target_rate_hz;
        break;
    case PARAM_CHORUS_DEPTH:
        value = chain->chorus.target_depth_ms;
        break;
    case PARAM_CHORUS_MIX:
        value = chain->chorus.target_mix;
        break;
    case PARAM_FLANGER_ENABLE:
        value = chain->flanger.enabled ? 1.0f : 0.0f;
        break;
    case PARAM_FLANGER_RATE:
        value = chain->flanger.target_rate_hz;
        break;
    case PARAM_FLANGER_DEPTH:
        value = chain->flanger.target_depth_ms;
        break;
    case PARAM_FLANGER_FEEDBACK:
        value = chain->flanger.target_feedback;
        break;
    case PARAM_FLANGER_MIX:
        value = chain->flanger.target_mix;
        break;
    case PARAM_VIBRATO_ENABLE:
        value = chain->vibrato.enabled ? 1.0f : 0.0f;
        break;
    case PARAM_VIBRATO_RATE:
        value = chain->vibrato.target_rate_hz;
        break;
    case PARAM_VIBRATO_DEPTH:
        value = chain->vibrato.target_depth_ms;
        break;
    case PARAM_DELAY_TIME:
        value = chain->delay.target_delay_ms;
        break;
    case PARAM_DELAY_FEEDBACK:
        value = chain->delay.target_feedback;
        break;
    case PARAM_DELAY_MIX:
        value = chain->delay.target_mix;
        break;
    case PARAM_BPM:
        value = chain->bpm;
        break;
    case PARAM_DELAY_SYNC:
        value = chain->delay.tempo_sync ? 1.0f : 0.0f;
        break;
    case PARAM_DELAY_DIVISION:
        value = chain->delay.note_division;
        break;
    case PARAM_OUTPUT_LEVEL:
        value = chain->output.target_gain;
        break;
    default:
        value = 0.0f;
        break;
    }
    portEXIT_CRITICAL(&s_param_mux);
    return value;
}

esp_err_t effect_chain_import_preset(effect_chain_t *chain, const preset_data_t *preset)
{
    if (!chain || !preset || !preset->valid) {
        return ESP_ERR_INVALID_ARG;
    }

    effect_chain_set_bypass(chain, preset->bypass);
    for (int i = 0; i < PARAM_COUNT; ++i) {
        (void)effect_chain_set_param(chain, (fx_param_id_t)i, preset->params[i]);
    }
    return ESP_OK;
}

esp_err_t effect_chain_export_preset(const effect_chain_t *chain, preset_data_t *preset)
{
    if (!chain || !preset) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(preset, 0, sizeof(*preset));
    preset->magic = PRESET_MAGIC;
    preset->version = PRESET_VERSION;
    preset->valid = true;
    preset->bypass = chain->bypass;
    strncpy(preset->name, "Snapshot", sizeof(preset->name) - 1U);
    for (int i = 0; i < PARAM_COUNT; ++i) {
        preset->params[i] = effect_chain_get_param(chain, (fx_param_id_t)i);
    }
    return ESP_OK;
}

static void effect_chain_start_transition(effect_chain_t *chain, float duration_ms)
{
    if (!chain) {
        return;
    }
    float samples_f = chain->sample_rate * duration_ms / 1000.0f;
    if (samples_f < 1.0f) {
        samples_f = (float)FX_TRANSITION_FALLBACK_SAMPLES;
    }
    chain->transition_samples = (uint32_t)(samples_f + 0.5f);
    if (chain->transition_samples < 1U) {
        chain->transition_samples = 1U;
    }
    chain->transition_count = 0;
    chain->transition_state = FX_TRANSITION_FADE_OUT;
}

static void effect_chain_apply_pending(effect_chain_t *chain)
{
    if (!chain) {
        return;
    }
    if (chain->has_pending_preset) {
        (void)effect_chain_import_preset(chain, &chain->pending_preset);
        chain->has_pending_preset = false;
    }
    if (chain->has_pending_bypass) {
        chain->bypass = chain->pending_bypass;
        chain->has_pending_bypass = false;
    }
}

static void effect_chain_start_preset_transition(effect_chain_t *chain, const preset_data_t *preset)
{
    if (!chain || !preset) {
        return;
    }
    chain->pending_preset = *preset;
    chain->has_pending_preset = true;
    effect_chain_start_transition(chain, FX_TRANSITION_PRESET_MS);
}

void effect_chain_apply_command(effect_chain_t *chain, const fx_command_t *cmd)
{
    if (!chain || !cmd) {
        return;
    }

    switch (cmd->type) {
    case FX_CMD_SET_PARAM:
        (void)effect_chain_set_param(chain, cmd->data.set_param.param, cmd->data.set_param.value);
        break;
    case FX_CMD_SET_BYPASS:
        chain->pending_bypass = cmd->data.set_bypass.bypass;
        chain->has_pending_bypass = true;
        effect_chain_start_transition(chain, FX_TRANSITION_BYPASS_MS);
        break;
    case FX_CMD_SET_TAP_TEMPO:
        chain->bpm = dsp_clipf(cmd->data.set_tap_tempo.bpm, 30.0f, 240.0f);
        effect_delay_set_bpm(&chain->delay, chain->bpm);
        break;
    case FX_CMD_APPLY_PRESET_SNAPSHOT: {
        preset_data_t preset;
        memset(&preset, 0, sizeof(preset));
        preset.magic = cmd->data.apply_preset_snapshot.magic;
        preset.version = cmd->data.apply_preset_snapshot.version;
        strncpy(preset.name, cmd->data.apply_preset_snapshot.name, sizeof(preset.name) - 1U);
        preset.valid = cmd->data.apply_preset_snapshot.valid;
        preset.bypass = cmd->data.apply_preset_snapshot.bypass;
        for (int i = 0; i < PARAM_COUNT; ++i) {
            preset.params[i] = cmd->data.apply_preset_snapshot.params[i];
        }
        preset.crc32 = cmd->data.apply_preset_snapshot.crc32;
        effect_chain_start_preset_transition(chain, &preset);
        break;
    }
    case FX_CMD_SET_NODE_ENABLE:
        if (cmd->data.set_node_enable.node > FX_NODE_INPUT && cmd->data.set_node_enable.node < FX_NODE_COUNT &&
            cmd->data.set_node_enable.node != FX_NODE_OUTPUT && cmd->data.set_node_enable.node != FX_NODE_COMPRESSOR) {
            chain->node_enabled[cmd->data.set_node_enable.node] = cmd->data.set_node_enable.enabled;
            switch (cmd->data.set_node_enable.node) {
            case FX_NODE_CHORUS:
                effect_mod_delay_set_enabled(&chain->chorus, cmd->data.set_node_enable.enabled);
                break;
            case FX_NODE_FLANGER:
                effect_mod_delay_set_enabled(&chain->flanger, cmd->data.set_node_enable.enabled);
                break;
            case FX_NODE_VIBRATO:
                effect_mod_delay_set_enabled(&chain->vibrato, cmd->data.set_node_enable.enabled);
                break;
            default:
                break;
            }
            effect_chain_start_transition(chain, FX_TRANSITION_BYPASS_MS);
        }
        break;
    case FX_CMD_SET_NODE_BYPASS:
        if (cmd->data.set_node_bypass.node > FX_NODE_INPUT && cmd->data.set_node_bypass.node < FX_NODE_COUNT &&
            cmd->data.set_node_bypass.node != FX_NODE_OUTPUT && cmd->data.set_node_bypass.node != FX_NODE_COMPRESSOR) {
            chain->node_bypass[cmd->data.set_node_bypass.node] = cmd->data.set_node_bypass.bypass;
            effect_chain_start_transition(chain, FX_TRANSITION_BYPASS_MS);
        }
        break;
    case FX_CMD_SET_METRONOME:
        break;
    default:
        break;
    }
}






