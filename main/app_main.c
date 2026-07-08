#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"

#include "app_config.h"
#include "board_pins.h"
#include "board_support.h"
#include "app_state.h"
#include "audio_i2s.h"
#include "es8311_codec.h"
#include "dsp_common.h"
#include "effect_chain.h"
#include "fx_command.h"
#include "metronome.h"
#include "tap_tempo.h"
#include "tuner.h"
#include "input_control.h"
#include "menu_model.h"
#include "preset_storage.h"
#include "ui_manager.h"
#include "voice_prompt.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define TUNER_BUFFER_SIZE 4096
#define TUNER_ANALYZE_PERIOD_MS 150
#define UI_PAGE_SWITCH_DEBOUNCE_US 120000LL
#define DEFAULT_TREMOLO_DEPTH 0.50f
#define DEFAULT_DELAY_MIX 0.30f

static const char *TAG = "app_main";
static app_mode_t s_mode = APP_DEFAULT_MODE;
static effect_chain_t s_chain;
static app_audio_meter_t s_meter = {.input_peak_db = -120.0f, .output_peak_db = -120.0f};
static float s_ui_param_cache[PARAM_COUNT];
static int64_t s_ui_param_dirty_until_us[PARAM_COUNT];
static tap_tempo_t s_tap_tempo;
static metronome_t s_metronome;
static float s_bpm = 120.0f;
static bool s_metronome_enabled;
static tuner_t s_tuner_audio;
static tuner_t s_tuner_analysis;
static float s_tuner_freq;
static float s_tuner_cents;
static float s_tuner_confidence;
static char s_tuner_note[4] = "--";
static uint8_t s_preset_slot;
static char s_preset_name[PRESET_NAME_LEN] = "Clean";
static char s_preset_notice[16];
static ui_page_t s_ui_page = UI_PAGE_HOME;
static int64_t s_last_page_switch_us;
static fx_param_group_t s_selected_group = FX_PARAM_GROUP_DISTORTION;
static fx_param_id_t s_selected_param = PARAM_DRIVE;
static uint8_t s_selected_node;
static bool s_node_enabled[FX_NODE_COUNT] = {true, true, false, true, true, false, false, false, false, false, true};
static int s_metronome_beats = 4;
static float s_metronome_volume = 0.5f;
static int64_t s_input_clip_hold_until_us;
static int64_t s_output_clip_hold_until_us;
static portMUX_TYPE s_mode_mux = portMUX_INITIALIZER_UNLOCKED;
static portMUX_TYPE s_meter_mux = portMUX_INITIALIZER_UNLOCKED;
static portMUX_TYPE s_tempo_mux = portMUX_INITIALIZER_UNLOCKED;
static portMUX_TYPE s_tuner_mux = portMUX_INITIALIZER_UNLOCKED;

static float ui_param_cache_get(fx_param_id_t param);
static void ui_param_cache_mark_dirty(fx_param_id_t param);
static void sync_node_enabled_from_param_cache(void)
{
    s_node_enabled[FX_NODE_INPUT] = true;
    s_node_enabled[FX_NODE_GATE] = ui_param_cache_get(PARAM_NOISE_GATE_ENABLE) >= 0.5f;
    s_node_enabled[FX_NODE_COMPRESSOR] = false;
    s_node_enabled[FX_NODE_DRIVE] = true;
    s_node_enabled[FX_NODE_TONE] = true;
    s_node_enabled[FX_NODE_CHORUS] = ui_param_cache_get(PARAM_CHORUS_ENABLE) >= 0.5f;
    s_node_enabled[FX_NODE_FLANGER] = ui_param_cache_get(PARAM_FLANGER_ENABLE) >= 0.5f;
    s_node_enabled[FX_NODE_VIBRATO] = ui_param_cache_get(PARAM_VIBRATO_ENABLE) >= 0.5f;
    s_node_enabled[FX_NODE_TREMOLO] = ui_param_cache_get(PARAM_TREMOLO_DEPTH) > 0.001f;
    s_node_enabled[FX_NODE_DELAY] = ui_param_cache_get(PARAM_DELAY_MIX) > 0.001f;
    s_node_enabled[FX_NODE_OUTPUT] = true;
}

const char *app_mode_to_string(app_mode_t mode)
{
    switch (mode) {
    case APP_MODE_TEST_TONE:
        return "TEST_TONE";
    case APP_MODE_PASSTHROUGH:
        return "PASSTHROUGH";
    case APP_MODE_EFFECT:
        return "EFFECT";
    case APP_MODE_BYPASS:
        return "BYPASS";
    default:
        return "UNKNOWN";
    }
}

void app_set_mode(app_mode_t mode)
{
    if (mode < APP_MODE_TEST_TONE || mode > APP_MODE_BYPASS) {
        return;
    }
    portENTER_CRITICAL(&s_mode_mux);
    s_mode = mode;
    portEXIT_CRITICAL(&s_mode_mux);
    if (!fx_command_post_bypass(mode == APP_MODE_BYPASS)) {
        ESP_LOGW(TAG, "FX command queue full; bypass command dropped");
    }
    (void)voice_prompt_say_mode(mode);
}

app_mode_t app_get_mode(void)
{
    app_mode_t mode;
    portENTER_CRITICAL(&s_mode_mux);
    mode = s_mode;
    portEXIT_CRITICAL(&s_mode_mux);
    return mode;
}

void app_next_mode(void)
{
    app_mode_t mode = app_get_mode();
    mode = (mode == APP_MODE_BYPASS) ? APP_MODE_TEST_TONE : (app_mode_t)(mode + 1);
    app_set_mode(mode);
}

void app_meter_update(float input_peak, float output_peak)
{
    app_audio_meter_t meter = {
        .input_peak_db = 20.0f * log10f(input_peak + 0.000001f),
        .output_peak_db = 20.0f * log10f(output_peak + 0.000001f),
    };
    portENTER_CRITICAL(&s_meter_mux);
    s_meter = meter;
    portEXIT_CRITICAL(&s_meter_mux);
}

app_audio_meter_t app_meter_get(void)
{
    app_audio_meter_t meter;
    portENTER_CRITICAL(&s_meter_mux);
    meter = s_meter;
    portEXIT_CRITICAL(&s_meter_mux);
    return meter;
}

void app_set_bpm(float bpm)
{
    if (bpm < 30.0f) {
        bpm = 30.0f;
    } else if (bpm > 240.0f) {
        bpm = 240.0f;
    }
    portENTER_CRITICAL(&s_tempo_mux);
    s_bpm = bpm;
    portEXIT_CRITICAL(&s_tempo_mux);
}

float app_get_bpm(void)
{
    float bpm;
    portENTER_CRITICAL(&s_tempo_mux);
    bpm = s_bpm;
    portEXIT_CRITICAL(&s_tempo_mux);
    return bpm;
}

void app_set_metronome_enabled(bool enabled)
{
    portENTER_CRITICAL(&s_tempo_mux);
    s_metronome_enabled = enabled;
    portEXIT_CRITICAL(&s_tempo_mux);
}

bool app_get_metronome_enabled(void)
{
    bool enabled;
    portENTER_CRITICAL(&s_tempo_mux);
    enabled = s_metronome_enabled;
    portEXIT_CRITICAL(&s_tempo_mux);
    return enabled;
}

static void tuner_push_audio_block(const float *input, size_t n)
{
    portENTER_CRITICAL(&s_tuner_mux);
    tuner_push_block(&s_tuner_audio, input, n);
    portEXIT_CRITICAL(&s_tuner_mux);
}

static bool tuner_prepare_analysis(void)
{
    bool ready = false;
    portENTER_CRITICAL(&s_tuner_mux);
    if (s_tuner_audio.filled || s_tuner_audio.write_pos >= (s_tuner_audio.size / 2U)) {
        float *audio_buffer = s_tuner_audio.buffer;
        s_tuner_audio.buffer = s_tuner_analysis.buffer;
        s_tuner_analysis.buffer = audio_buffer;

        s_tuner_analysis.size = s_tuner_audio.size;
        s_tuner_analysis.sample_rate = s_tuner_audio.sample_rate;
        s_tuner_analysis.write_pos = s_tuner_audio.write_pos;
        s_tuner_analysis.filled = s_tuner_audio.filled;

        s_tuner_audio.write_pos = 0;
        s_tuner_audio.filled = false;
        ready = true;
    }
    portEXIT_CRITICAL(&s_tuner_mux);
    return ready;
}

static void tuner_update_cached_result(void)
{
    s_tuner_freq = tuner_get_frequency(&s_tuner_analysis);
    s_tuner_cents = tuner_get_cents(&s_tuner_analysis);
    s_tuner_confidence = tuner_get_confidence(&s_tuner_analysis);
    strncpy(s_tuner_note, tuner_get_note_name(&s_tuner_analysis), sizeof(s_tuner_note) - 1U);
    s_tuner_note[sizeof(s_tuner_note) - 1U] = '\0';
}

static void tuner_maybe_analyze(void)
{
    static int64_t s_last_analyze_us;
    int64_t now_us = esp_timer_get_time();
    if (now_us - s_last_analyze_us < (int64_t)TUNER_ANALYZE_PERIOD_MS * 1000) {
        return;
    }
    s_last_analyze_us = now_us;

    if (tuner_prepare_analysis()) {
        (void)tuner_analyze(&s_tuner_analysis);
        tuner_update_cached_result();
    }
}

static float block_peak_float(const float *samples, size_t n)
{
    float peak = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        float v = fabsf(samples[i]);
        if (v > peak) {
            peak = v;
        }
    }
    return peak;
}


static float ui_param_cache_get(fx_param_id_t param)
{
    if (param < 0 || param >= PARAM_COUNT) {
        return 0.0f;
    }
    return s_ui_param_cache[param];
}

static void ui_param_cache_set(fx_param_id_t param, float value)
{
    if (param < 0 || param >= PARAM_COUNT) {
        return;
    }
    const fx_param_desc_t *desc = fx_param_get_desc(param);
    if (value < desc->min_value) {
        value = desc->min_value;
    } else if (value > desc->max_value) {
        value = desc->max_value;
    }
    if (desc->step > 0.0f) {
        value = roundf(value / desc->step) * desc->step;
        if (value < desc->min_value) {
            value = desc->min_value;
        } else if (value > desc->max_value) {
            value = desc->max_value;
        }
    }
    s_ui_param_cache[param] = value;
}

static void ui_param_cache_mark_dirty(fx_param_id_t param)
{
    if (param < 0 || param >= PARAM_COUNT) {
        return;
    }
    s_ui_param_dirty_until_us[param] = esp_timer_get_time() + 250000LL;
}



static bool param_belongs_to_group(fx_param_id_t param, fx_param_group_t group)
{
    return param >= 0 && param < PARAM_COUNT && fx_param_get_group(param) == group;
}

static bool group_has_params(fx_param_group_t group)
{
    for (int i = 0; i < PARAM_COUNT; ++i) {
        if (param_belongs_to_group((fx_param_id_t)i, group)) {
            return true;
        }
    }
    return false;
}
static fx_param_id_t first_param_in_group(fx_param_group_t group)
{
    for (int i = 0; i < PARAM_COUNT; ++i) {
        if (param_belongs_to_group((fx_param_id_t)i, group)) {
            return (fx_param_id_t)i;
        }
    }
    return PARAM_DRIVE;
}

static void select_group(fx_param_group_t group)
{
    if (group < 0 || group >= FX_PARAM_GROUP_COUNT) {
        group = FX_PARAM_GROUP_INPUT;
    }
    s_selected_group = group;
    s_selected_param = first_param_in_group(group);
}

static void select_next_group(int delta)
{
    int group = (int)s_selected_group;
    for (int step = 0; step < FX_PARAM_GROUP_COUNT; ++step) {
        group += delta;
        if (group < 0) {
            group = FX_PARAM_GROUP_COUNT - 1;
        } else if (group >= FX_PARAM_GROUP_COUNT) {
            group = 0;
        }
        if (group_has_params((fx_param_group_t)group)) {
            select_group((fx_param_group_t)group);
            return;
        }
    }
}

static void select_next_param_in_group(int delta)
{
    int start = (int)s_selected_param;
    for (int step = 1; step <= PARAM_COUNT; ++step) {
        int next = start + step * delta;
        while (next < 0) {
            next += PARAM_COUNT;
        }
        while (next >= PARAM_COUNT) {
            next -= PARAM_COUNT;
        }
        if (param_belongs_to_group((fx_param_id_t)next, s_selected_group)) {
            s_selected_param = (fx_param_id_t)next;
            return;
        }
    }
}

static void adjust_selected_param(int direction)
{
    const fx_param_desc_t *desc = fx_param_get_desc(s_selected_param);
    float value = ui_param_cache_get(s_selected_param) + (direction > 0 ? desc->step : -desc->step);
    if (value < desc->min_value) {
        value = desc->min_value;
    } else if (value > desc->max_value) {
        value = desc->max_value;
    }
    if (fx_command_post_set_param(s_selected_param, value)) {
        ui_param_cache_set(s_selected_param, value);
        if (s_selected_param == PARAM_BPM) {
            app_set_bpm(value);
        }
    } else {
        ESP_LOGW(TAG, "FX command queue full; param command dropped");
    }
}

static fx_param_id_t node_primary_param(uint8_t node)
{
    switch (node) {
    case FX_NODE_GATE:
        return PARAM_GATE_THRESHOLD;
    case FX_NODE_DRIVE:
        return PARAM_DRIVE;
    case FX_NODE_TONE:
        return PARAM_TONE;
    case FX_NODE_CHORUS:
        return PARAM_CHORUS_MIX;
    case FX_NODE_FLANGER:
        return PARAM_FLANGER_MIX;
    case FX_NODE_VIBRATO:
        return PARAM_VIBRATO_DEPTH;
    case FX_NODE_TREMOLO:
        return PARAM_TREMOLO_DEPTH;
    case FX_NODE_DELAY:
        return PARAM_DELAY_MIX;
    default:
        return PARAM_COUNT;
    }
}

static bool set_param_from_ui(fx_param_id_t param, float value, const char *label)
{
    if (fx_command_post_set_param(param, value)) {
        ui_param_cache_set(param, value);
        ESP_LOGI(TAG, "%s param=%d value=%.3f", label ? label : "set param", param, value);
        return true;
    }
    ESP_LOGW(TAG, "FX command queue full; %s dropped", label ? label : "param command");
    return false;
}

static void toggle_selected_node(void)
{
    switch (s_selected_node) {
    case FX_NODE_GATE:
        (void)set_param_from_ui(PARAM_NOISE_GATE_ENABLE,
                                ui_param_cache_get(PARAM_NOISE_GATE_ENABLE) >= 0.5f ? 0.0f : 1.0f,
                                "toggle gate");
        break;
    case FX_NODE_CHORUS:
        (void)set_param_from_ui(PARAM_CHORUS_ENABLE,
                                ui_param_cache_get(PARAM_CHORUS_ENABLE) >= 0.5f ? 0.0f : 1.0f,
                                "toggle chorus");
        break;
    case FX_NODE_FLANGER:
        (void)set_param_from_ui(PARAM_FLANGER_ENABLE,
                                ui_param_cache_get(PARAM_FLANGER_ENABLE) >= 0.5f ? 0.0f : 1.0f,
                                "toggle flanger");
        break;
    case FX_NODE_VIBRATO:
        (void)set_param_from_ui(PARAM_VIBRATO_ENABLE,
                                ui_param_cache_get(PARAM_VIBRATO_ENABLE) >= 0.5f ? 0.0f : 1.0f,
                                "toggle vibrato");
        break;
    case FX_NODE_TREMOLO:
        (void)set_param_from_ui(PARAM_TREMOLO_DEPTH,
                                ui_param_cache_get(PARAM_TREMOLO_DEPTH) > 0.001f ? 0.0f : DEFAULT_TREMOLO_DEPTH,
                                "toggle tremolo");
        break;
    case FX_NODE_DELAY:
        (void)set_param_from_ui(PARAM_DELAY_MIX,
                                ui_param_cache_get(PARAM_DELAY_MIX) > 0.001f ? 0.0f : DEFAULT_DELAY_MIX,
                                "toggle delay");
        break;
    case FX_NODE_INPUT:
    case FX_NODE_OUTPUT:
    case FX_NODE_COMPRESSOR:
        ESP_LOGW(TAG, "node %u is not toggleable", (unsigned)s_selected_node);
        break;
    case FX_NODE_DRIVE:
    case FX_NODE_TONE:
        ESP_LOGW(TAG, "node %u is fixed ON; bypass not supported yet", (unsigned)s_selected_node);
        break;
    default:
        ESP_LOGW(TAG, "unknown node %u toggle ignored", (unsigned)s_selected_node);
        break;
    }
}

static void post_metronome_state(void)
{
    fx_command_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.type = FX_CMD_SET_METRONOME;
    cmd.data.set_metronome.enabled = s_metronome_enabled;
    cmd.data.set_metronome.beats_per_bar = s_metronome_beats;
    cmd.data.set_metronome.volume = s_metronome_volume;
    if (!fx_command_post(&cmd)) {
        ESP_LOGW(TAG, "FX command queue full; metronome command dropped");
    }
}
static void ui_param_cache_apply_preset(const preset_data_t *preset)
{
    if (!preset) {
        return;
    }
    for (int i = 0; i < PARAM_COUNT; ++i) {
        ui_param_cache_set((fx_param_id_t)i, preset->params[i]);
    }
}

static void ui_param_cache_sync_from_chain(void)
{
    int64_t now = esp_timer_get_time();
    for (int i = 0; i < PARAM_COUNT; ++i) {
        if (now < s_ui_param_dirty_until_us[i]) {
            continue;
        }
        s_ui_param_cache[i] = effect_chain_get_param(&s_chain, (fx_param_id_t)i);
    }
}

static bool handle_ui_param_change(fx_param_id_t param, float value, bool final, void *user_data)
{
    (void)user_data;
    if (param < 0 || param >= PARAM_COUNT) {
        return false;
    }
    ui_param_cache_set(param, value);
    ui_param_cache_mark_dirty(param);
    if (param == PARAM_BPM) {
        app_set_bpm(ui_param_cache_get(param));
    }
    bool ok = fx_command_post_set_param(param, ui_param_cache_get(param));
    if (!ok) {
        ESP_LOGW(TAG, "FX command queue full; slider param=%d value=%.3f dropped", param, ui_param_cache_get(param));
        return false;
    }
    if (final) {
        ESP_LOGI(TAG, "slider param commit id=%d value=%.3f", param, ui_param_cache_get(param));
    } else {
        ESP_LOGI(TAG, "slider param realtime id=%d value=%.3f", param, ui_param_cache_get(param));
    }
    return true;
}
static void preset_copy_name(const preset_data_t *preset)
{
    if (!preset) {
        return;
    }
    const char *name = preset->name[0] ? preset->name : "Preset";
    if (strncmp(name, "Slot ", 5) == 0 && name[5] >= '0' && name[5] <= '9' &&
        name[6] >= '0' && name[6] <= '9' && name[7] == ' ') {
        name += 8;
    }
    strncpy(s_preset_name, name, sizeof(s_preset_name) - 1U);
    s_preset_name[sizeof(s_preset_name) - 1U] = '\0';
}

static void set_preset_notice(const char *notice)
{
    if (!notice) {
        s_preset_notice[0] = '\0';
        return;
    }
    strncpy(s_preset_notice, notice, sizeof(s_preset_notice) - 1U);
    s_preset_notice[sizeof(s_preset_notice) - 1U] = '\0';
}
static void preset_fill_from_ui_cache(preset_data_t *preset)
{
    if (!preset) {
        return;
    }
    memset(preset, 0, sizeof(*preset));
    preset->magic = PRESET_MAGIC;
    preset->version = PRESET_VERSION;
    preset->valid = true;
    preset->bypass = app_get_mode() == APP_MODE_BYPASS;
    const char *default_name = preset_storage_default_name(s_preset_slot);
    if (default_name) {
        strncpy(preset->name, default_name, sizeof(preset->name) - 1U);
    } else {
        snprintf(preset->name, sizeof(preset->name), "Slot %02u", (unsigned)s_preset_slot + 1U);
    }
    for (int i = 0; i < PARAM_COUNT; ++i) {
        preset->params[i] = ui_param_cache_get((fx_param_id_t)i);
    }
}

static bool preset_post_snapshot(const preset_data_t *preset)
{
    if (!preset) {
        return false;
    }
    fx_command_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.type = FX_CMD_APPLY_PRESET_SNAPSHOT;
    cmd.data.apply_preset_snapshot.magic = preset->magic;
    cmd.data.apply_preset_snapshot.version = preset->version;
    strncpy(cmd.data.apply_preset_snapshot.name, preset->name, sizeof(cmd.data.apply_preset_snapshot.name) - 1U);
    cmd.data.apply_preset_snapshot.valid = preset->valid;
    cmd.data.apply_preset_snapshot.bypass = preset->bypass;
    for (int i = 0; i < PARAM_COUNT; ++i) {
        cmd.data.apply_preset_snapshot.params[i] = preset->params[i];
    }
    cmd.data.apply_preset_snapshot.crc32 = preset->crc32;
    return fx_command_post(&cmd);
}

static void preset_select_slot(int delta)
{
    int slot = (int)s_preset_slot + delta;
    if (slot < 0) {
        slot = PRESET_SLOT_COUNT - 1;
    } else if (slot >= PRESET_SLOT_COUNT) {
        slot = 0;
    }
    s_preset_slot = (uint8_t)slot;
    set_preset_notice("");

    preset_data_t preset;
    esp_err_t err = preset_storage_load_slot(s_preset_slot, &preset);
    if (err == ESP_ERR_NOT_FOUND) {
        err = preset_storage_factory_default(s_preset_slot, &preset);
    }
    if (err == ESP_OK) {
        preset_copy_name(&preset);
    } else {
        ESP_LOGW(TAG, "Preset preview slot %u failed: %s", (unsigned)s_preset_slot, esp_err_to_name(err));
        const char *name = preset_storage_default_name(s_preset_slot);
        if (name) {
            strncpy(s_preset_name, name, sizeof(s_preset_name) - 1U);
            s_preset_name[sizeof(s_preset_name) - 1U] = '\0';
        }
    }
}

static bool preset_load_current_slot(void)
{
    preset_data_t preset;
    esp_err_t err = preset_storage_load_slot(s_preset_slot, &preset);
    if (err == ESP_ERR_NOT_FOUND) {
        err = preset_storage_factory_default(s_preset_slot, &preset);
    } else if (err != ESP_OK) {
        ESP_LOGW(TAG, "Preset load slot %u failed: %s", (unsigned)s_preset_slot, esp_err_to_name(err));
        set_preset_notice("Load failed");
        return false;
    }

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Preset factory default slot %u failed: %s", (unsigned)s_preset_slot, esp_err_to_name(err));
        set_preset_notice("Load failed");
        return false;
    }

    ui_param_cache_apply_preset(&preset);
    preset_copy_name(&preset);
    sync_node_enabled_from_param_cache();
    if (!preset_post_snapshot(&preset)) {
        ESP_LOGW(TAG, "FX command queue full; preset load dropped");
        set_preset_notice("Load failed");
        return false;
    }
    set_preset_notice("Loaded");
    return true;
}

static bool preset_save_current_slot(void)
{
    preset_data_t preset;
    preset_fill_from_ui_cache(&preset);
    esp_err_t err = preset_storage_save_slot(s_preset_slot, &preset);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Preset save slot %u failed: %s", (unsigned)s_preset_slot, esp_err_to_name(err));
        set_preset_notice("Save failed");
        return false;
    }
    preset_copy_name(&preset);
    set_preset_notice("Saved");
    return true;
}
static void audio_apply_pending_commands(void)
{
    fx_command_t cmd;
    for (int i = 0; i < 16; ++i) {
        if (!fx_command_receive(&cmd)) {
            break;
        }
        effect_chain_apply_command(&s_chain, &cmd);
        if (cmd.type == FX_CMD_SET_TAP_TEMPO) {
            metronome_set_bpm(&s_metronome, cmd.data.set_tap_tempo.bpm);
        } else if (cmd.type == FX_CMD_SET_METRONOME) {
            metronome_set_enabled(&s_metronome, cmd.data.set_metronome.enabled);
            metronome_set_beats_per_bar(&s_metronome, cmd.data.set_metronome.beats_per_bar);
            metronome_set_volume(&s_metronome, cmd.data.set_metronome.volume);
        }
    }
}
static void audio_task(void *arg)
{
    (void)arg;
    int16_t i2s_in[APP_AUDIO_BLOCK_SAMPLES];
    int16_t i2s_out[APP_AUDIO_BLOCK_SAMPLES];
    float fx_in[APP_AUDIO_BLOCK_SAMPLES];
    float fx_out[APP_AUDIO_BLOCK_SAMPLES];
    float phase = 0.0f;
    const float phase_inc = 2.0f * (float)M_PI * 440.0f / (float)APP_SAMPLE_RATE_HZ;

    ESP_ERROR_CHECK(audio_i2s_start());

    while (true) {
        audio_apply_pending_commands();
        app_mode_t mode = app_get_mode();

        if (mode == APP_MODE_TEST_TONE) {
            float out_peak = 0.0f;
            for (size_t i = 0; i < APP_AUDIO_BLOCK_SAMPLES; ++i) {
                float sample = 0.2f * sinf(phase);
                phase += phase_inc;
                if (phase >= 2.0f * (float)M_PI) {
                    phase -= 2.0f * (float)M_PI;
                }
                sample = dsp_clipf(sample + metronome_process_sample(&s_metronome), -1.0f, 1.0f);
                fx_out[i] = sample;
                i2s_out[i] = dsp_float_to_i16(sample);
                float abs_sample = fabsf(sample);
                if (abs_sample > out_peak) {
                    out_peak = abs_sample;
                }
            }
            app_meter_update(0.0f, out_peak);
            size_t written = 0;
            (void)audio_i2s_write(i2s_out, APP_AUDIO_BLOCK_SAMPLES, &written, 20);
            continue;
        }

        size_t read_samples = 0;
        esp_err_t err = audio_i2s_read(i2s_in, APP_AUDIO_BLOCK_SAMPLES, &read_samples, 20);
        if (err != ESP_OK || read_samples == 0) {
            memset(i2s_out, 0, sizeof(i2s_out));
            app_meter_update(0.0f, 0.0f);
            size_t written = 0;
            (void)audio_i2s_write(i2s_out, APP_AUDIO_BLOCK_SAMPLES, &written, 20);
            continue;
        }

        for (size_t i = 0; i < read_samples; ++i) {
            fx_in[i] = dsp_i16_to_float(i2s_in[i]);
        }
        tuner_push_audio_block(fx_in, read_samples);

        if (mode == APP_MODE_EFFECT) {
            effect_chain_process_block(&s_chain, fx_in, fx_out, read_samples);
        } else {
            memcpy(fx_out, fx_in, read_samples * sizeof(float));
        }

        for (size_t i = 0; i < read_samples; ++i) {
            fx_out[i] = dsp_clipf(fx_out[i] + metronome_process_sample(&s_metronome), -1.0f, 1.0f);
            i2s_out[i] = dsp_float_to_i16(fx_out[i]);
        }

        app_meter_update(block_peak_float(fx_in, read_samples), block_peak_float(fx_out, read_samples));
        size_t written = 0;
        (void)audio_i2s_write(i2s_out, read_samples, &written, 20);
    }
}

static void handle_tap_tempo_event(void)
{
    uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);
    float bpm = 0.0f;
    if (tap_tempo_tap(&s_tap_tempo, now_ms, &bpm)) {
        if (fx_command_post_tap_tempo(bpm)) {
            app_set_bpm(bpm);
            ui_param_cache_set(PARAM_BPM, bpm);
        } else {
            ESP_LOGW(TAG, "FX command queue full; tap tempo command dropped");
        }
    }
}

static void cycle_clip_mode(void)
{
    float value = ui_param_cache_get(PARAM_CLIP_MODE) + 1.0f;
    if (value > 4.0f) {
        value = 0.0f;
    }
    if (fx_command_post_set_param(PARAM_CLIP_MODE, value)) {
        ui_param_cache_set(PARAM_CLIP_MODE, value);
    }
}

static void toggle_param_bool(fx_param_id_t param)
{
    float value = ui_param_cache_get(param) >= 0.5f ? 0.0f : 1.0f;
    if (fx_command_post_set_param(param, value)) {
        ui_param_cache_set(param, value);
    } else {
        ESP_LOGW(TAG, "FX command queue full; bool param command dropped");
    }
}
static bool switch_ui_page(ui_page_t target_page)
{
    int64_t now = esp_timer_get_time();
    if (target_page == s_ui_page) {
        ESP_LOGI(TAG, "ignore same page switch page=%d", target_page);
        return false;
    }
    if (s_last_page_switch_us != 0 && now - s_last_page_switch_us < UI_PAGE_SWITCH_DEBOUNCE_US) {
        ESP_LOGW(TAG, "ignore fast page switch target=%d", target_page);
        return false;
    }
    s_last_page_switch_us = now;
    s_ui_page = target_page;
    return true;
}
static void handle_metronome_toggle_event(void)
{
    app_set_metronome_enabled(!app_get_metronome_enabled());
    s_metronome_enabled = app_get_metronome_enabled();
    post_metronome_state();
}
static void control_task(void *arg)
{
    (void)arg;
    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        input_event_t event = input_control_poll();
        if (event != INPUT_EVENT_NONE) {
            ESP_LOGI(TAG, "control event=%d page=%d", event, s_ui_page);
        }
        tuner_maybe_analyze();
        ui_param_cache_sync_from_chain();

        switch (event) {
        case INPUT_EVENT_NONE:
            break;
        case INPUT_EVENT_PAGE_HOME:
        case INPUT_EVENT_TOUCH_BACK:
        case INPUT_EVENT_BACK_PRESS:
            (void)switch_ui_page(UI_PAGE_HOME);
            break;
        case INPUT_EVENT_PAGE_PARAMS:
        case INPUT_EVENT_TOUCH_PARAM_PREV:
        case INPUT_EVENT_TOUCH_PARAM_NEXT:
            (void)switch_ui_page(UI_PAGE_PARAMS);
            break;
        case INPUT_EVENT_PAGE_CHAIN:
            (void)switch_ui_page(UI_PAGE_CHAIN);
            break;
        case INPUT_EVENT_PAGE_TOOLS:
            (void)switch_ui_page(UI_PAGE_TOOLS);
            break;
        case INPUT_EVENT_PAGE_TUNER:
            (void)switch_ui_page(UI_PAGE_TUNER);
            break;
        case INPUT_EVENT_PAGE_METRONOME:
        case INPUT_EVENT_TOUCH_METRONOME:
            (void)switch_ui_page(UI_PAGE_METRONOME);
            break;
        case INPUT_EVENT_PAGE_PRESETS:
            (void)switch_ui_page(UI_PAGE_PRESETS);
            break;
        case INPUT_EVENT_BYPASS_TOGGLE:
            app_set_mode(app_get_mode() == APP_MODE_BYPASS ? APP_MODE_EFFECT : APP_MODE_BYPASS);
            break;
        case INPUT_EVENT_TOUCH_TAP:
            handle_tap_tempo_event();
            break;
        case INPUT_EVENT_PARAM_PREV_GROUP:
            select_next_group(-1);
            break;
        case INPUT_EVENT_PARAM_NEXT_GROUP:
            select_next_group(1);
            break;
        case INPUT_EVENT_PARAM_PREV:
            select_next_param_in_group(-1);
            break;
        case INPUT_EVENT_PARAM_NEXT:
            select_next_param_in_group(1);
            break;
        case INPUT_EVENT_PARAM_VALUE_DEC:
        case INPUT_EVENT_TOUCH_VALUE_DEC:
            adjust_selected_param(-1);
            break;
        case INPUT_EVENT_PARAM_VALUE_INC:
        case INPUT_EVENT_TOUCH_VALUE_INC:
            adjust_selected_param(1);
            break;
        case INPUT_EVENT_CHAIN_PREV_NODE:
            s_selected_node = s_selected_node == 0 ? FX_NODE_COUNT - 1 : (uint8_t)(s_selected_node - 1U);
            break;
        case INPUT_EVENT_CHAIN_NEXT_NODE:
            s_selected_node = (uint8_t)((s_selected_node + 1U) % FX_NODE_COUNT);
            break;
        case INPUT_EVENT_CHAIN_TOGGLE_NODE:
            toggle_selected_node();
            break;
        case INPUT_EVENT_CHAIN_NODE_PARAMS: {
            fx_param_id_t param = node_primary_param(s_selected_node);
            s_ui_page = UI_PAGE_PARAMS;
            if (param != PARAM_COUNT) {
                s_selected_group = fx_param_get_group(param);
                s_selected_param = param;
            }
            break;
        }
        case INPUT_EVENT_PARAM_GROUP_DRIVE:
            select_group(FX_PARAM_GROUP_DISTORTION);
            break;
        case INPUT_EVENT_PARAM_GROUP_TONE_CAB:
            select_group(FX_PARAM_GROUP_CAB);
            break;
        case INPUT_EVENT_PARAM_GROUP_MOD:
            select_group(FX_PARAM_GROUP_MOD);
            break;
        case INPUT_EVENT_PARAM_GROUP_DELAY:
            select_group(FX_PARAM_GROUP_DELAY);
            break;
        case INPUT_EVENT_PARAM_GROUP_GATE_LEVEL:
            select_group(FX_PARAM_GROUP_GATE);
            break;
        case INPUT_EVENT_PARAM_GROUP_TOOLS:
            select_group(FX_PARAM_GROUP_TOOLS);
            break;
        case INPUT_EVENT_CHAIN_SELECT_INPUT:
            s_selected_node = FX_NODE_INPUT;
            break;
        case INPUT_EVENT_CHAIN_SELECT_GATE:
            s_selected_node = FX_NODE_GATE;
            break;
        case INPUT_EVENT_CHAIN_SELECT_DRIVE:
            s_selected_node = FX_NODE_DRIVE;
            break;
        case INPUT_EVENT_CHAIN_SELECT_TONE:
            s_selected_node = FX_NODE_TONE;
            break;
        case INPUT_EVENT_CHAIN_SELECT_CAB:
            toggle_param_bool(PARAM_CAB_ENABLE);
            break;
        case INPUT_EVENT_CHAIN_SELECT_LIMITER:
            toggle_param_bool(PARAM_LIMITER_ENABLE);
            break;
        case INPUT_EVENT_CHAIN_SELECT_MOD:
            s_selected_node = FX_NODE_CHORUS;
            break;
        case INPUT_EVENT_CHAIN_SELECT_FLANGER:
            s_selected_node = FX_NODE_FLANGER;
            break;
        case INPUT_EVENT_CHAIN_SELECT_VIBRATO:
            s_selected_node = FX_NODE_VIBRATO;
            break;
        case INPUT_EVENT_CHAIN_SELECT_TREMOLO:
            s_selected_node = FX_NODE_TREMOLO;
            break;
        case INPUT_EVENT_CHAIN_SELECT_DELAY:
            s_selected_node = FX_NODE_DELAY;
            break;
        case INPUT_EVENT_CHAIN_SELECT_OUTPUT:
            s_selected_node = FX_NODE_OUTPUT;
            break;
        case INPUT_EVENT_CLIP_MODE_NEXT:
            cycle_clip_mode();
            break;
        case INPUT_EVENT_CAB_TOGGLE:
            toggle_param_bool(PARAM_CAB_ENABLE);
            break;
        case INPUT_EVENT_METRO_TOGGLE:
            handle_metronome_toggle_event();
            ESP_LOGI(TAG, "metro toggle enabled=%d", s_metronome_enabled);
            break;
        case INPUT_EVENT_METRO_BPM_DEC:
            app_set_bpm(app_get_bpm() - 1.0f);
            ui_param_cache_set(PARAM_BPM, app_get_bpm());
            if (!fx_command_post_tap_tempo(app_get_bpm())) {
                ESP_LOGW(TAG, "FX command queue full; metro bpm command dropped");
            }
            ESP_LOGI(TAG, "metro bpm=%.1f", app_get_bpm());
            break;
        case INPUT_EVENT_METRO_BPM_INC:
            app_set_bpm(app_get_bpm() + 1.0f);
            ui_param_cache_set(PARAM_BPM, app_get_bpm());
            if (!fx_command_post_tap_tempo(app_get_bpm())) {
                ESP_LOGW(TAG, "FX command queue full; metro bpm command dropped");
            }
            ESP_LOGI(TAG, "metro bpm=%.1f", app_get_bpm());
            break;
        case INPUT_EVENT_METRO_BEAT_DEC:
            if (s_metronome_beats > 1) s_metronome_beats--;
            post_metronome_state();
            ESP_LOGI(TAG, "metro beats=%d", s_metronome_beats);
            break;
        case INPUT_EVENT_METRO_BEAT_INC:
            if (s_metronome_beats < 12) s_metronome_beats++;
            post_metronome_state();
            ESP_LOGI(TAG, "metro beats=%d", s_metronome_beats);
            break;
        case INPUT_EVENT_METRO_VOLUME_DEC:
            s_metronome_volume -= 0.05f;
            if (s_metronome_volume < 0.0f) s_metronome_volume = 0.0f;
            post_metronome_state();
            ESP_LOGI(TAG, "metro volume=%.2f", s_metronome_volume);
            break;
        case INPUT_EVENT_METRO_VOLUME_INC:
            s_metronome_volume += 0.05f;
            if (s_metronome_volume > 1.0f) s_metronome_volume = 1.0f;
            post_metronome_state();
            ESP_LOGI(TAG, "metro volume=%.2f", s_metronome_volume);
            break;
        case INPUT_EVENT_TOUCH_PRESET_PREV:
            preset_select_slot(-1);
            break;
        case INPUT_EVENT_TOUCH_PRESET_NEXT:
            preset_select_slot(1);
            break;
        case INPUT_EVENT_TOUCH_PRESET_LOAD:
            (void)preset_load_current_slot();
            break;
        case INPUT_EVENT_TOUCH_PRESET_SAVE:
            (void)preset_save_current_slot();
            break;
        case INPUT_EVENT_MODE_PRESS:
        case INPUT_EVENT_TOUCH_MODE:
            app_next_mode();
            break;
        case INPUT_EVENT_ENCODER_LONG_PRESS:
            ESP_LOGW(TAG, "encoder long press not implemented yet");
            break;
        case INPUT_EVENT_TOUCH_CONFIRM:
            ESP_LOGW(TAG, "touch confirm not implemented yet");
            break;
        case INPUT_EVENT_ENCODER_CW:
            if (s_ui_page == UI_PAGE_PARAMS) select_next_param_in_group(1);
            else if (s_ui_page == UI_PAGE_CHAIN) s_selected_node = (uint8_t)((s_selected_node + 1U) % FX_NODE_COUNT);
            else if (s_ui_page == UI_PAGE_PRESETS) preset_select_slot(1);
            break;
        case INPUT_EVENT_ENCODER_CCW:
            if (s_ui_page == UI_PAGE_PARAMS) select_next_param_in_group(-1);
            else if (s_ui_page == UI_PAGE_CHAIN) s_selected_node = s_selected_node == 0 ? FX_NODE_COUNT - 1 : (uint8_t)(s_selected_node - 1U);
            else if (s_ui_page == UI_PAGE_PRESETS) preset_select_slot(-1);
            break;
        case INPUT_EVENT_ENCODER_PRESS:
            if (s_ui_page == UI_PAGE_HOME) s_ui_page = UI_PAGE_PARAMS;
            else if (s_ui_page == UI_PAGE_PARAMS) adjust_selected_param(1);
            else if (s_ui_page == UI_PAGE_CHAIN) toggle_selected_node();
            break;
        default:
            ESP_LOGW(TAG, "unhandled input event=%d", event);
            break;
        }

        sync_node_enabled_from_param_cache();
        app_audio_meter_t meter = app_meter_get();
        int64_t now_us = esp_timer_get_time();
        if (meter.input_peak_db >= -0.2f) {
            s_input_clip_hold_until_us = now_us + 800000LL;
        }
        if (meter.output_peak_db >= -0.2f) {
            s_output_clip_hold_until_us = now_us + 800000LL;
        }

        ui_state_t state;
        memset(&state, 0, sizeof(state));
        state.mode = app_get_mode();
        state.page = s_ui_page;
        state.preset_slot = s_preset_slot;
        strncpy(state.preset_name, s_preset_name, sizeof(state.preset_name) - 1U);
        strncpy(state.preset_notice, s_preset_notice, sizeof(state.preset_notice) - 1U);
        state.selected_group = s_selected_group;
        state.selected_param = s_selected_param;
        state.selected_param_value = ui_param_cache_get(s_selected_param);
        for (int i = 0; i < PARAM_COUNT; ++i) {
            state.params[i] = ui_param_cache_get((fx_param_id_t)i);
        }
        state.selected_node = s_selected_node;
        for (int i = 0; i < FX_NODE_COUNT; ++i) {
            state.node_enabled[i] = s_node_enabled[i];
        }
        state.input_peak_db = meter.input_peak_db;
        state.output_peak_db = meter.output_peak_db;
        state.input_clip = now_us < s_input_clip_hold_until_us;
        state.output_clip = now_us < s_output_clip_hold_until_us;
        state.bpm = app_get_bpm();
        state.tuner_active = s_ui_page == UI_PAGE_TUNER;
        strncpy(state.tuner_note, s_tuner_note, sizeof(state.tuner_note) - 1U);
        state.tuner_freq = s_tuner_freq;
        state.tuner_cents = s_tuner_cents;
        state.tuner_confidence = s_tuner_confidence;
        state.metronome_enabled = app_get_metronome_enabled();
        state.metronome_beats = s_metronome_beats;
        state.metronome_volume = s_metronome_volume;
        ui_manager_update(&state);

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_CONTROL_TASK_PERIOD_MS));
    }
}
void app_main(void)
{
    ESP_LOGI(TAG, "ESP32-P4 realtime audio distortion demo boot");

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    board_support_config_t board_cfg = {
        .enable_lcd = true,
        .enable_touch = true,
        .enable_audio = AUDIO_USE_BSP_CODEC_INIT,
    };
    esp_err_t board_err = board_support_init(&board_cfg);
    if (board_err != ESP_OK) {
        ESP_LOGW(TAG, "Board support init returned %s; fallback paths may be used", esp_err_to_name(board_err));
    }

#if !AUDIO_USE_BSP_CODEC_INIT
    es8311_codec_config_t codec_cfg = {
        .i2c_port = BOARD_I2C_PORT,
        .i2c_sda_gpio = BOARD_I2C_SDA_GPIO,
        .i2c_scl_gpio = BOARD_I2C_SCL_GPIO,
        .i2c_addr = BOARD_ES8311_I2C_ADDR,
        .sample_rate = APP_SAMPLE_RATE_HZ,
        .bits_per_sample = APP_BITS_PER_SAMPLE,
        .mclk_gpio = BOARD_I2S_MCLK_GPIO,
        .bclk_gpio = BOARD_I2S_BCLK_GPIO,
        .ws_gpio = BOARD_I2S_WS_GPIO,
        .dout_gpio = BOARD_I2S_DOUT_GPIO,
        .din_gpio = BOARD_I2S_DIN_GPIO,
    };
    ESP_ERROR_CHECK(es8311_codec_init(&codec_cfg));
#else
    if (!board_support_audio_ready()) {
        ESP_LOGE(TAG, "BSP ES8311 audio init failed");
    }

    esp_codec_dev_handle_t spk = board_support_get_speaker_codec();
    esp_codec_dev_handle_t mic = board_support_get_mic_codec();
    if (spk && mic) {
        ESP_ERROR_CHECK(audio_i2s_init_with_codec(spk, mic));
        ESP_LOGI(TAG, "Audio I/O bound to BSP codec handles");
    } else
#endif

#if AUDIO_USE_CUSTOM_I2S_STREAM
    {
    audio_i2s_config_t i2s_cfg = {
        .i2s_port = BOARD_I2S_PORT,
        .sample_rate = APP_SAMPLE_RATE_HZ,
        .bits_per_sample = APP_BITS_PER_SAMPLE,
        .dma_frame_num = APP_AUDIO_BLOCK_SAMPLES,
        .dma_desc_num = 6,
        .mclk_gpio = BOARD_I2S_MCLK_GPIO,
        .bclk_gpio = BOARD_I2S_BCLK_GPIO,
        .ws_gpio = BOARD_I2S_WS_GPIO,
        .dout_gpio = BOARD_I2S_DOUT_GPIO,
        .din_gpio = BOARD_I2S_DIN_GPIO,
    };
    ESP_ERROR_CHECK(audio_i2s_init(&i2s_cfg));
    }
#else
    ESP_LOGE(TAG, "BSP audio stream backend is not implemented yet; enable AUDIO_USE_CUSTOM_I2S_STREAM");
#endif

    ESP_ERROR_CHECK(fx_command_queue_init());
    ui_manager_set_param_change_cb(handle_ui_param_change, NULL);
    tap_tempo_init(&s_tap_tempo, s_bpm);
    metronome_init(&s_metronome, (float)APP_SAMPLE_RATE_HZ);
    ESP_ERROR_CHECK(tuner_init(&s_tuner_audio, (float)APP_SAMPLE_RATE_HZ, TUNER_BUFFER_SIZE));
    ESP_ERROR_CHECK(tuner_init(&s_tuner_analysis, (float)APP_SAMPLE_RATE_HZ, TUNER_BUFFER_SIZE));
    ESP_ERROR_CHECK(effect_chain_init(&s_chain, (float)APP_SAMPLE_RATE_HZ));
    (void)preset_storage_init();
    preset_data_t boot_preset;
    esp_err_t preset_err = preset_storage_load_slot(s_preset_slot, &boot_preset);
    if (preset_err != ESP_OK && preset_err != ESP_ERR_NOT_FOUND) {
        (void)preset_storage_factory_default(s_preset_slot, &boot_preset);
    }
    (void)effect_chain_import_preset(&s_chain, &boot_preset);
    ui_param_cache_apply_preset(&boot_preset);
    preset_copy_name(&boot_preset);
    sync_node_enabled_from_param_cache();

    ESP_ERROR_CHECK(input_control_init());
    menu_model_init();
    ESP_ERROR_CHECK(ui_manager_init());
    ESP_ERROR_CHECK(voice_prompt_init());
    ui_manager_show_boot();
    (void)voice_prompt_play(VOICE_PROMPT_BOOT);
    (void)voice_prompt_say_mode(app_get_mode());

    ESP_LOGI(TAG, "Creating audio task, block=%d samples", APP_AUDIO_BLOCK_SAMPLES);
    BaseType_t ok = xTaskCreatePinnedToCore(audio_task, "audio_task", APP_AUDIO_TASK_STACK, NULL,
                                           APP_AUDIO_TASK_PRIORITY, NULL, APP_AUDIO_TASK_CORE);
    if (ok != pdPASS) {
        ui_manager_show_error("audio task create failed");
        (void)voice_prompt_play(VOICE_PROMPT_ERROR_I2S);
    }

    ok = xTaskCreate(control_task, "control_task", APP_CONTROL_TASK_STACK, NULL,
                     APP_CONTROL_TASK_PRIORITY, NULL);
    if (ok != pdPASS) {
        ui_manager_show_error("control task create failed");
    }
}



















