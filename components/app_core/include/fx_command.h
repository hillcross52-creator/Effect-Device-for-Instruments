#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "fx_params.h"

#define FX_PRESET_NAME_LEN 24

typedef enum {
    FX_CMD_SET_PARAM = 0,
    FX_CMD_SET_BYPASS,
    FX_CMD_SET_TAP_TEMPO,
    FX_CMD_SET_NODE_ENABLE,
    FX_CMD_SET_NODE_BYPASS,
    FX_CMD_SET_METRONOME,
    FX_CMD_APPLY_PRESET_SNAPSHOT,
} fx_command_type_t;

typedef enum {
    FX_NODE_INPUT = 0,
    FX_NODE_GATE,
    FX_NODE_COMPRESSOR,
    FX_NODE_DRIVE,
    FX_NODE_TONE,
    FX_NODE_CHORUS,
    FX_NODE_FLANGER,
    FX_NODE_VIBRATO,
    FX_NODE_TREMOLO,
    FX_NODE_DELAY,
    FX_NODE_OUTPUT,
    FX_NODE_COUNT,
} fx_command_node_t;

typedef struct {
    fx_command_type_t type;
    union {
        struct {
            fx_param_id_t param;
            float value;
        } set_param;
        struct {
            bool bypass;
        } set_bypass;
        struct {
            float bpm;
        } set_tap_tempo;
        struct {
            fx_command_node_t node;
            bool enabled;
        } set_node_enable;
        struct {
            fx_command_node_t node;
            bool bypass;
        } set_node_bypass;
        struct {
            bool enabled;
            int beats_per_bar;
            float volume;
        } set_metronome;
        struct {
            uint32_t magic;
            uint32_t version;
            char name[FX_PRESET_NAME_LEN];
            bool valid;
            bool bypass;
            float params[PARAM_COUNT];
            uint32_t crc32;
        } apply_preset_snapshot;
    } data;
} fx_command_t;

esp_err_t fx_command_queue_init(void);
bool fx_command_post(const fx_command_t *cmd);
bool fx_command_receive(fx_command_t *cmd);
bool fx_command_post_set_param(fx_param_id_t param, float value);
bool fx_command_post_bypass(bool bypass);
bool fx_command_post_tap_tempo(float bpm);
bool fx_command_post_metronome(bool enabled);
