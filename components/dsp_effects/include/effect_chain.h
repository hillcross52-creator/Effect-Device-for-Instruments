#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "effect_boost.h"
#include "effect_distortion.h"
#include "effect_noise_gate.h"
#include "effect_mod_delay.h"
#include "effect_tremolo.h"
#include "effect_delay.h"
#include "fx_params.h"
#include "fx_command.h"
#include "preset_storage.h"

typedef struct {
    bool bypass;
    float sample_rate;
    float bpm;
    bool node_enabled[FX_NODE_COUNT];
    bool node_bypass[FX_NODE_COUNT];
    effect_noise_gate_t gate;
    effect_distortion_t distortion;
    effect_mod_delay_t chorus;
    effect_mod_delay_t flanger;
    effect_mod_delay_t vibrato;
    effect_tremolo_t tremolo;
    effect_delay_t delay;
    effect_boost_t output;
    preset_data_t pending_preset;
    bool has_pending_preset;
    bool has_pending_bypass;
    bool pending_bypass;
    uint32_t transition_samples;
    uint32_t transition_count;
    float transition_gain;
    int transition_state;
} effect_chain_t;

esp_err_t effect_chain_init(effect_chain_t *chain, float sample_rate);
void effect_chain_deinit(effect_chain_t *chain);
void effect_chain_set_bypass(effect_chain_t *chain, bool bypass);
float effect_chain_process_sample(effect_chain_t *chain, float x);
void effect_chain_process_block(effect_chain_t *chain, const float *in, float *out, size_t n);
esp_err_t effect_chain_set_param(effect_chain_t *chain, fx_param_id_t param, float value);
float effect_chain_get_param(const effect_chain_t *chain, fx_param_id_t param);
void effect_chain_apply_command(effect_chain_t *chain, const fx_command_t *cmd);
esp_err_t effect_chain_import_preset(effect_chain_t *chain, const preset_data_t *preset);
esp_err_t effect_chain_export_preset(const effect_chain_t *chain, preset_data_t *preset);
