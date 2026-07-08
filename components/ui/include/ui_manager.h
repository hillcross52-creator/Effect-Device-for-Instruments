#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "app_state.h"
#include "fx_params.h"
#include "fx_command.h"
#include "preset_storage.h"

#define UI_ENABLE_P4_LCD       1
#define UI_ENABLE_LOG_FALLBACK 1
#define UI_REFRESH_HZ          5

typedef enum {
    UI_PAGE_HOME = 0,
    UI_PAGE_PARAMS,
    UI_PAGE_CHAIN,
    UI_PAGE_TOOLS,
    UI_PAGE_TUNER,
    UI_PAGE_METRONOME,
    UI_PAGE_PRESETS,
} ui_page_t;

typedef struct {
    app_mode_t mode;
    ui_page_t page;

    uint8_t preset_slot;
    char preset_name[PRESET_NAME_LEN];
    char preset_notice[16];

    fx_param_group_t selected_group;
    fx_param_id_t selected_param;
    float selected_param_value;
    float params[PARAM_COUNT];

    uint8_t selected_node;
    bool node_enabled[FX_NODE_COUNT];

    float input_peak_db;
    float output_peak_db;
    bool input_clip;
    bool output_clip;

    float bpm;

    bool tuner_active;
    char tuner_note[4];
    float tuner_freq;
    float tuner_cents;
    float tuner_confidence;

    bool metronome_enabled;
    int metronome_beats;
    float metronome_volume;
} ui_state_t;

typedef bool (*ui_param_change_cb_t)(fx_param_id_t param, float value, bool final, void *user_data);

esp_err_t ui_manager_init(void);
void ui_manager_set_param_change_cb(ui_param_change_cb_t cb, void *user_data);
void ui_manager_update(const ui_state_t *state);
void ui_manager_show_boot(void);
void ui_manager_show_error(const char *msg);


