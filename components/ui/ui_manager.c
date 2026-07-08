#include "ui_manager.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "esp_err.h"
#include "board_support.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "input_control.h"
#include "lvgl.h"

LV_FONT_DECLARE(ui_font_cn_22);

static const char *TAG = "ui";

/* ---------- color palette ---------- */
#define UI_COLOR_BG       0x101820
#define UI_COLOR_PANEL    0x18232E
#define UI_COLOR_PANEL_2  0x1F2B35
#define UI_COLOR_GREEN    0x2F6F5E
#define UI_COLOR_BLUE     0x2E5C7A
#define UI_COLOR_RED      0x7A2E3A
#define UI_COLOR_DISABLED 0x38424B
#define UI_COLOR_TEXT     0xE9EEF2
#define UI_COLOR_MUTED    0x9AA7B2

/* ---------- screen / display ---------- */
#define UI_SCREEN_W       1024
#define UI_SCREEN_H       600

/* ---------- three‑section layout ---------- */
#define UI_HEADER_H       76
#define UI_NAV_H          78
#define UI_CONTENT_Y      UI_HEADER_H
#define UI_CONTENT_H      (UI_SCREEN_H - UI_HEADER_H - UI_NAV_H)
#define UI_NAV_Y          (UI_SCREEN_H - UI_NAV_H)

/* ---------- spacing ---------- */
#define UI_MARGIN_X       24
#define UI_MARGIN_Y       16
#define UI_GAP_X          16
#define UI_GAP_Y          14

/* ---------- common control heights ---------- */
#define UI_BTN_H          52
#define UI_CARD_H         58
#define UI_SMALL_BTN_H    44
#define UI_RADIUS         8

/* ---------- slider / preset ---------- */
#define UI_PARAM_ROWS     PARAM_COUNT
#define UI_PRESET_ROWS    8
#define UI_SLIDER_SCALE   1000
#define UI_SLIDER_POST_US 40000LL

static lv_obj_t *s_screen;
static lv_obj_t *s_header_area;
static lv_obj_t *s_content_area;
static lv_obj_t *s_nav_area;
static lv_obj_t *s_nav_buttons[6];
static ui_page_t s_current_page = (ui_page_t)-1;
static bool s_page_built;
static ui_state_t s_last_state;
static bool s_has_state;
static bool s_lvgl_ready;
static int64_t s_last_refresh_us;
static lv_style_t s_style_cn_22;
static bool s_style_cn_22_inited;
static lv_obj_t *s_label_preset;
static lv_obj_t *s_label_mode;
static lv_obj_t *s_label_bpm;
static lv_obj_t *s_label_clip_mode;
static lv_obj_t *s_bar_input;
static lv_obj_t *s_bar_output;
static lv_obj_t *s_label_input_db;
static lv_obj_t *s_label_output_db;
static lv_obj_t *s_label_input_clip;
static lv_obj_t *s_label_output_clip;
static lv_obj_t *s_tuner_note_label;
static lv_obj_t *s_tuner_freq_label;
static lv_obj_t *s_tuner_cents_label;
static lv_obj_t *s_tuner_status_label;
static lv_obj_t *s_tuner_bar;
static ui_param_change_cb_t s_param_change_cb;
static void *s_param_change_user_data;
static lv_obj_t *panel(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color);
static lv_obj_t *label_at(lv_obj_t *parent, const char *text, int x, int y, int w, int h);
static lv_obj_t *label_aligned_at(lv_obj_t *parent, const char *text, int x, int y, int w, int h, lv_text_align_t align);


typedef struct {
    lv_obj_t *container;
    lv_obj_t *name_label;
    lv_obj_t *slider;
    lv_obj_t *value_label;
    fx_param_id_t param_id;
    float min_value;
    float max_value;
    float step;
    bool is_integer;
    bool realtime_send;
    bool dragging;
    int64_t last_post_us;
    float pending_value;
} ui_param_slider_t;

static ui_param_slider_t s_home_sliders[3];
static ui_param_slider_t s_param_sliders[UI_PARAM_ROWS];
static ui_param_slider_t s_mode_sliders[3];

static const char *clip_mode_name(int mode)
{
    static const char *names[] = {"Clean", "Soft", "Hard", "Asym", "Fuzz"};
    if (mode < 0 || mode >= 5) {
        mode = 0;
    }
    return names[mode];
}

static bool param_is_bool(fx_param_id_t param)
{
    return param == PARAM_CAB_ENABLE || param == PARAM_LIMITER_ENABLE || param == PARAM_NOISE_GATE_ENABLE ||
           param == PARAM_CHORUS_ENABLE || param == PARAM_FLANGER_ENABLE || param == PARAM_VIBRATO_ENABLE ||
           param == PARAM_DELAY_SYNC;
}

static bool param_is_integer(fx_param_id_t param)
{
    return param == PARAM_CLIP_MODE || param_is_bool(param);
}

static void format_param_value(fx_param_id_t param, float value, char *buf, size_t len)
{
    switch (param) {
    case PARAM_INPUT_GAIN:
        snprintf(buf, len, "%+.1f dB", value);
        break;
    case PARAM_LEVEL: {
        float db = -30.0f + value * 36.0f / 100.0f;
        snprintf(buf, len, "%.0f  %.1f dB", value, db);
        break;
    }
    case PARAM_CLIP_MODE:
        snprintf(buf, len, "%s", clip_mode_name((int)(value + 0.5f)));
        break;
    case PARAM_CAB_ENABLE:
    case PARAM_LIMITER_ENABLE:
    case PARAM_NOISE_GATE_ENABLE:
    case PARAM_CHORUS_ENABLE:
    case PARAM_FLANGER_ENABLE:
    case PARAM_VIBRATO_ENABLE:
    case PARAM_DELAY_SYNC:
        snprintf(buf, len, "%s", value >= 0.5f ? "ON" : "OFF");
        break;
    case PARAM_DRIVE:
    case PARAM_TONE:
        snprintf(buf, len, "%.0f%%", value);
        break;
    case PARAM_TREMOLO_DEPTH:
    case PARAM_CHORUS_MIX:
    case PARAM_FLANGER_MIX:
    case PARAM_DELAY_FEEDBACK:
    case PARAM_DELAY_MIX:
    case PARAM_OUTPUT_LEVEL:
        snprintf(buf, len, "%.0f%%", value * 100.0f);
        break;
    default: {
        const fx_param_desc_t *desc = fx_param_get_desc(param);
        if (param_is_integer(param)) {
            snprintf(buf, len, "%.0f %s", value, desc->unit ? desc->unit : "");
        } else if (desc->unit && desc->unit[0]) {
            snprintf(buf, len, "%.1f %s", value, desc->unit);
        } else {
            snprintf(buf, len, "%.2f", value);
        }
        break;
    }
    }
}

static float clamp_float(float value, float min_value, float max_value)
{
    if (value < min_value) {
        return min_value;
    }
    if (value > max_value) {
        return max_value;
    }
    return value;
}

static float quantize_param_value(const ui_param_slider_t *item, float value)
{
    value = clamp_float(value, item->min_value, item->max_value);
    if (item->step > 0.0f) {
        value = roundf(value / item->step) * item->step;
        value = clamp_float(value, item->min_value, item->max_value);
    } else if (item->is_integer) {
        value = roundf(value);
    }
    return value;
}

static void ui_update_value_label(ui_param_slider_t *item, float value)
{
    char text[64];
    format_param_value(item->param_id, value, text, sizeof(text));
    lv_label_set_text(item->value_label, text);
}

static bool ui_submit_param_change(ui_param_slider_t *item, float value, bool final)
{
    if (!s_param_change_cb) {
        ESP_LOGW(TAG, "param change without app callback id=%d value=%.3f", item->param_id, value);
        return false;
    }
    bool ok = s_param_change_cb(item->param_id, value, final, s_param_change_user_data);
    if (ok) {
        item->last_post_us = esp_timer_get_time();
        ESP_LOGI(TAG, "param %s id=%d value=%.3f", final ? "commit" : "realtime", item->param_id, value);
    } else {
        ESP_LOGW(TAG, "failed to post param id=%d value=%.3f", item->param_id, value);
    }
    return ok;
}

static int32_t param_to_slider_value(const ui_param_slider_t *item, float value)
{
    float span = item->max_value - item->min_value;
    if (span <= 0.0f) {
        return 0;
    }
    value = quantize_param_value(item, value);
    float norm = (value - item->min_value) / span;
    norm = clamp_float(norm, 0.0f, 1.0f);
    return (int32_t)(norm * UI_SLIDER_SCALE + 0.5f);
}

static float slider_to_param_value(const ui_param_slider_t *item, int32_t slider_value)
{
    slider_value = (int32_t)clamp_float((float)slider_value, 0.0f, (float)UI_SLIDER_SCALE);
    float norm = (float)slider_value / (float)UI_SLIDER_SCALE;
    float value = item->min_value + norm * (item->max_value - item->min_value);
    return quantize_param_value(item, value);
}

static void ui_param_slider_event_cb(lv_event_t *e)
{
    ui_param_slider_t *item = (ui_param_slider_t *)lv_event_get_user_data(e);
    if (!item) {
        return;
    }
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        item->dragging = true;
        return;
    }
    if (code != LV_EVENT_VALUE_CHANGED && code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST) {
        return;
    }

    float value = slider_to_param_value(item, lv_slider_get_value(item->slider));
    item->pending_value = value;
    ui_update_value_label(item, value);

    bool final = code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST;
    int64_t now = esp_timer_get_time();
    bool should_post = final || (item->realtime_send && now - item->last_post_us >= UI_SLIDER_POST_US);
    if (should_post) {
        (void)ui_submit_param_change(item, value, final);
    }
    if (final) {
        item->dragging = false;
    }
}
static void ui_param_slider_refresh(ui_param_slider_t *item, float value)
{
    if (!item || !item->slider || item->dragging) {
        return;
    }
    lv_slider_set_value(item->slider, param_to_slider_value(item, value), LV_ANIM_OFF);
    ui_update_value_label(item, value);
}

static void ui_param_slider_create(lv_obj_t *parent, ui_param_slider_t *item, fx_param_id_t param,
                                   float value, int x, int y, int w, int h)
{
    const fx_param_desc_t *desc = fx_param_get_desc(param);
    memset(item, 0, sizeof(*item));
    item->param_id = param;
    item->min_value = desc->min_value;
    item->max_value = desc->max_value;
    item->step = desc->step;
    item->is_integer = param_is_integer(param);
    item->realtime_send = !param_is_integer(param);
    item->container = panel(parent, x, y, w, h, UI_COLOR_PANEL_2);
    if (w < 300) {
        item->name_label = label_aligned_at(item->container, desc->name, 8, 4, w - 16, 22, LV_TEXT_ALIGN_CENTER);
        item->value_label = label_aligned_at(item->container, "", 8, 26, w - 16, 22, LV_TEXT_ALIGN_CENTER);
        item->slider = lv_slider_create(item->container);
        lv_obj_set_pos(item->slider, 12, h - 26);
        lv_obj_set_size(item->slider, w - 24, 18);
    } else {
        item->name_label = label_at(item->container, desc->name, 12, 8, w - 190, 28);
        item->value_label = label_aligned_at(item->container, "", w - 170, 8, 150, 28, LV_TEXT_ALIGN_RIGHT);
        item->slider = lv_slider_create(item->container);
        lv_obj_set_pos(item->slider, 12, h - 38);
        lv_obj_set_size(item->slider, w - 24, 24);
    }
    lv_slider_set_range(item->slider, 0, UI_SLIDER_SCALE);
    lv_obj_clear_flag(item->slider, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(item->slider, lv_color_hex(UI_COLOR_GREEN), LV_PART_INDICATOR);
    lv_obj_add_event_cb(item->slider, ui_param_slider_event_cb, LV_EVENT_PRESSED, item);
    lv_obj_add_event_cb(item->slider, ui_param_slider_event_cb, LV_EVENT_VALUE_CHANGED, item);
    lv_obj_add_event_cb(item->slider, ui_param_slider_event_cb, LV_EVENT_RELEASED, item);
    lv_obj_add_event_cb(item->slider, ui_param_slider_event_cb, LV_EVENT_PRESS_LOST, item);
    ui_param_slider_refresh(item, value);
}
static void ui_init_cn_font_style(void)
{
    if (s_style_cn_22_inited) {
        return;
    }
    lv_style_init(&s_style_cn_22);
    lv_style_set_text_font(&s_style_cn_22, &ui_font_cn_22);
    lv_style_set_text_color(&s_style_cn_22, lv_color_hex(UI_COLOR_TEXT));
    s_style_cn_22_inited = true;
}

static const char *mode_to_short_string(app_mode_t mode)
{
    switch (mode) {
    case APP_MODE_TEST_TONE:
        return "TEST";
    case APP_MODE_PASSTHROUGH:
        return "PASS";
    case APP_MODE_EFFECT:
        return "EFFECT";
    case APP_MODE_BYPASS:
        return "BYPASS";
    default:
        return "UNKNOWN";
    }
}

static uint32_t mode_color(app_mode_t mode)
{
    switch (mode) {
    case APP_MODE_EFFECT:
        return UI_COLOR_GREEN;
    case APP_MODE_BYPASS:
        return UI_COLOR_RED;
    case APP_MODE_TEST_TONE:
        return UI_COLOR_BLUE;
    case APP_MODE_PASSTHROUGH:
        return UI_COLOR_MUTED;
    default:
        return UI_COLOR_TEXT;
    }
}
static const char *page_to_string(ui_page_t page)
{
    switch (page) {
    case UI_PAGE_HOME: return "HOME";
    case UI_PAGE_PARAMS: return "PARAMS";
    case UI_PAGE_CHAIN: return "CHAIN";
    case UI_PAGE_TOOLS: return "TOOLS";
    case UI_PAGE_TUNER: return "TUNER";
    case UI_PAGE_METRONOME: return "METRO";
    case UI_PAGE_PRESETS: return "PRESETS";
    default: return "UNKNOWN";
    }
}

static const char *node_name(uint8_t node)
{
    static const char *names[FX_NODE_COUNT] = {
        "Input", "Gate", "Comp", "Drive", "Tone", "Chorus", "Flanger", "Vibrato", "Tremolo", "Delay", "Output"
    };
    return node < FX_NODE_COUNT ? names[node] : "Node";
}

static input_event_t node_select_event(uint8_t node)
{
    switch (node) {
    case FX_NODE_INPUT:
        return INPUT_EVENT_CHAIN_SELECT_INPUT;
    case FX_NODE_GATE:
        return INPUT_EVENT_CHAIN_SELECT_GATE;
    case FX_NODE_DRIVE:
        return INPUT_EVENT_CHAIN_SELECT_DRIVE;
    case FX_NODE_TONE:
        return INPUT_EVENT_CHAIN_SELECT_TONE;
    case FX_NODE_CHORUS:
        return INPUT_EVENT_CHAIN_SELECT_MOD;
    case FX_NODE_FLANGER:
        return INPUT_EVENT_CHAIN_SELECT_FLANGER;
    case FX_NODE_VIBRATO:
        return INPUT_EVENT_CHAIN_SELECT_VIBRATO;
    case FX_NODE_TREMOLO:
        return INPUT_EVENT_CHAIN_SELECT_TREMOLO;
    case FX_NODE_DELAY:
        return INPUT_EVENT_CHAIN_SELECT_DELAY;
    case FX_NODE_OUTPUT:
        return INPUT_EVENT_CHAIN_SELECT_OUTPUT;
    default:
        return INPUT_EVENT_NONE;
    }
}

static const char *tuner_status(float cents, float confidence)
{
    if (confidence <= 0.0f) {
        return "--";
    }
    if (cents < -5.0f) {
        return "Low";
    }
    if (cents > 5.0f) {
        return "High";
    }
    return "OK";
}

static int db_to_bar_value(float db)
{
    if (db < -60.0f) {
        db = -60.0f;
    } else if (db > 0.0f) {
        db = 0.0f;
    }
    return (int)((db + 60.0f) * 100.0f);
}

static void touch_button_cb(lv_event_t *event)
{
    input_event_t input_event = (input_event_t)(intptr_t)lv_event_get_user_data(event);
    esp_err_t err = input_control_post_event(input_event);


    lv_point_t p;
    lv_indev_t *indev = lv_indev_active();
    if (indev) {
        lv_indev_get_point(indev, &p);
        ESP_LOGI(TAG, "touch event=%d x=%d y=%d queue=%s",
                 input_event, (int)p.x, (int)p.y, esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "touch event=%d queue=%s", input_event, esp_err_to_name(err));
    }
}

static lv_obj_t *ui_create_cn_label(lv_obj_t *parent, const char *text)
{
    ui_init_cn_font_style();
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_add_style(label, &s_style_cn_22, 0);
    lv_label_set_text(label, text);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    return label;
}

static lv_obj_t *ui_create_cn_button(lv_obj_t *parent, const char *text)
{
    ui_init_cn_font_style();
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_t *label = lv_label_create(btn);
    lv_obj_add_style(label, &s_style_cn_22, 0);
    lv_label_set_text(label, text);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(label, LV_PCT(92));
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(label);
    return btn;
}

static lv_obj_t *panel(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_90, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, UI_RADIUS, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    return obj;
}

static lv_obj_t *label_aligned_at(lv_obj_t *parent, const char *text, int x, int y, int w, int h, lv_text_align_t align)
{
    lv_obj_t *label = ui_create_cn_label(parent, text);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_size(label, w, h);
    lv_obj_set_style_text_align(label, align, 0);
    return label;
}

static lv_obj_t *label_at(lv_obj_t *parent, const char *text, int x, int y, int w, int h)
{
    return label_aligned_at(parent, text, x, y, w, h, LV_TEXT_ALIGN_LEFT);
}

static lv_obj_t *button_at(lv_obj_t *parent, const char *text, int x, int y, int w, int h, input_event_t event)
{
    lv_obj_t *btn = ui_create_cn_button(parent, text);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_size(btn, w, h);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(btn, lv_color_hex(UI_COLOR_BLUE), 0);
    lv_obj_set_style_radius(btn, UI_RADIUS, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_add_event_cb(btn, touch_button_cb, LV_EVENT_CLICKED, (void *)(intptr_t)event);
    return btn;
}

static void title(lv_obj_t *root, const char *page)
{
    (void)root;
    char text[96];
    snprintf(text, sizeof(text), "ESP32-P4 AUDIO DIST     %s", page);
    int label_w = UI_SCREEN_W - UI_MARGIN_X * 2;
    lv_obj_t *label = label_aligned_at(s_header_area, text, UI_MARGIN_X, 8, label_w, UI_HEADER_H - 16, LV_TEXT_ALIGN_LEFT);
    lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), 0);
}

static void bottom_nav(lv_obj_t *root, ui_page_t page)
{
    (void)root;
    static const struct {
        const char *name;
        ui_page_t page;
        input_event_t event;
    } items[] = {
        {"Home",   UI_PAGE_HOME,     INPUT_EVENT_PAGE_HOME},
        {"Params", UI_PAGE_PARAMS,   INPUT_EVENT_PAGE_PARAMS},
        {"Chain",  UI_PAGE_CHAIN,    INPUT_EVENT_PAGE_CHAIN},
        {"Preset", UI_PAGE_PRESETS,  INPUT_EVENT_PAGE_PRESETS},
        {"Tuner",  UI_PAGE_TUNER,    INPUT_EVENT_PAGE_TUNER},
        {"Metro",  UI_PAGE_METRONOME, INPUT_EVENT_PAGE_METRONOME},
    };
    const int count = 6;
    const int total_gap = UI_GAP_X * (count - 1);
    const int btn_w = (UI_SCREEN_W - UI_MARGIN_X * 2 - total_gap) / count;
    const int btn_h = UI_SMALL_BTN_H;
    const int y = (UI_NAV_H - btn_h) / 2;
    for (int i = 0; i < count; ++i) {
        if (!s_nav_buttons[i]) {
            s_nav_buttons[i] = button_at(s_nav_area, items[i].name,
                                         UI_MARGIN_X + i * (btn_w + UI_GAP_X), y, btn_w, btn_h, items[i].event);
        }
        lv_obj_set_style_bg_color(s_nav_buttons[i],
                                  lv_color_hex(items[i].page == page ? UI_COLOR_GREEN : UI_COLOR_BLUE), 0);
    }
}

static void render_home(const ui_state_t *state)
{
    title(s_header_area, "HOME");

    /* left info panel */
    lv_obj_t *left = panel(s_content_area, UI_MARGIN_X, UI_MARGIN_Y, 456, 360, UI_COLOR_PANEL);
    /* right quick-slider panel */
    int right_x = UI_MARGIN_X + 456 + UI_GAP_X;   /* 24+456+16=496 */
    int right_w = UI_SCREEN_W - right_x - UI_MARGIN_X;  /* 1024-496-24=504 */
    lv_obj_t *right = panel(s_content_area, right_x, UI_MARGIN_Y, right_w, 360, UI_COLOR_PANEL_2);

    char text[128];
    snprintf(text, sizeof(text), "Preset  %02u  %s", (unsigned)state->preset_slot + 1U, state->preset_name);
    s_label_preset = label_at(left, text, 18, 18, 410, 28);
    snprintf(text, sizeof(text), "MODE: %s", mode_to_short_string(state->mode));
    s_label_mode = label_at(left, text, 18, 56, 410, 28);
    lv_obj_set_style_text_color(s_label_mode, lv_color_hex(mode_color(state->mode)), 0);
    snprintf(text, sizeof(text), "BPM  %.1f", state->bpm);
    s_label_bpm = label_at(left, text, 18, 94, 180, 28);

    char mode_text[64];
    format_param_value(PARAM_CLIP_MODE, state->params[PARAM_CLIP_MODE], mode_text, sizeof(mode_text));
    snprintf(text, sizeof(text), "Clip  %s", mode_text);
    s_label_clip_mode = label_at(left, text, 18, 132, 410, 28);

    snprintf(text, sizeof(text), "IN %.1f dBFS", state->input_peak_db);
    s_label_input_db = label_at(left, text, 18, 180, 190, 24);
    s_bar_input = lv_bar_create(left);
    lv_obj_set_pos(s_bar_input, 18, 210);
    lv_obj_set_size(s_bar_input, 400, 18);
    lv_bar_set_range(s_bar_input, 0, 6000);
    lv_bar_set_value(s_bar_input, db_to_bar_value(state->input_peak_db), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_bar_input, lv_color_hex(state->input_clip ? UI_COLOR_RED : UI_COLOR_GREEN), LV_PART_INDICATOR);
    s_label_input_clip = label_at(left, state->input_clip ? "CLIP" : "", 220, 180, 80, 24);

    snprintf(text, sizeof(text), "OUT %.1f dBFS", state->output_peak_db);
    s_label_output_db = label_at(left, text, 18, 248, 190, 24);
    s_bar_output = lv_bar_create(left);
    lv_obj_set_pos(s_bar_output, 18, 278);
    lv_obj_set_size(s_bar_output, 400, 18);
    lv_bar_set_range(s_bar_output, 0, 6000);
    lv_bar_set_value(s_bar_output, db_to_bar_value(state->output_peak_db), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_bar_output, lv_color_hex(state->output_clip ? UI_COLOR_RED : UI_COLOR_GREEN), LV_PART_INDICATOR);
    s_label_output_clip = label_at(left, state->output_clip ? "CLIP" : "", 220, 248, 80, 24);

    /* right panel sliders and quick buttons */
    int slider_w = right_w - 56;
    ui_param_slider_create(right, &s_home_sliders[0], PARAM_DRIVE, state->params[PARAM_DRIVE], 28, 24, slider_w, 84);
    ui_param_slider_create(right, &s_home_sliders[1], PARAM_TONE,  state->params[PARAM_TONE],  28, 118, slider_w, 84);
    ui_param_slider_create(right, &s_home_sliders[2], PARAM_LEVEL, state->params[PARAM_LEVEL], 28, 212, slider_w, 84);

    int btn_y = 306;
    int btn_small_w = (right_w - 56 - UI_GAP_X * 3) / 4;
    button_at(right, "Params", 28,                    btn_y, btn_small_w, UI_SMALL_BTN_H, INPUT_EVENT_PAGE_PARAMS);
    button_at(right, "Chain",  28 + btn_small_w + UI_GAP_X, btn_y, btn_small_w, UI_SMALL_BTN_H, INPUT_EVENT_PAGE_CHAIN);
    button_at(right, "Preset", 28 + 2*(btn_small_w + UI_GAP_X), btn_y, btn_small_w, UI_SMALL_BTN_H, INPUT_EVENT_PAGE_PRESETS);
    button_at(right, state->mode == APP_MODE_BYPASS ? "FX ON" : "BYPASS",
              28 + 3*(btn_small_w + UI_GAP_X), btn_y, btn_small_w, UI_SMALL_BTN_H, INPUT_EVENT_BYPASS_TOGGLE);
}
static void update_home(const ui_state_t *state)
{
    char text[128];
    snprintf(text, sizeof(text), "Preset  %02u  %s", (unsigned)state->preset_slot + 1U, state->preset_name);
    lv_label_set_text(s_label_preset, text);
    snprintf(text, sizeof(text), "MODE: %s", mode_to_short_string(state->mode));
    lv_label_set_text(s_label_mode, text);
    lv_obj_set_style_text_color(s_label_mode, lv_color_hex(mode_color(state->mode)), 0);
    snprintf(text, sizeof(text), "BPM  %.1f", state->bpm);
    lv_label_set_text(s_label_bpm, text);
    char mode_text[64];
    format_param_value(PARAM_CLIP_MODE, state->params[PARAM_CLIP_MODE], mode_text, sizeof(mode_text));
    snprintf(text, sizeof(text), "Clip  %s", mode_text);
    lv_label_set_text(s_label_clip_mode, text);
    snprintf(text, sizeof(text), "IN %.1f dBFS", state->input_peak_db);
    lv_label_set_text(s_label_input_db, text);
    lv_bar_set_value(s_bar_input, db_to_bar_value(state->input_peak_db), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_bar_input, lv_color_hex(state->input_clip ? UI_COLOR_RED : UI_COLOR_GREEN), LV_PART_INDICATOR);
    lv_label_set_text(s_label_input_clip, state->input_clip ? "CLIP" : "");
    snprintf(text, sizeof(text), "OUT %.1f dBFS", state->output_peak_db);
    lv_label_set_text(s_label_output_db, text);
    lv_bar_set_value(s_bar_output, db_to_bar_value(state->output_peak_db), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_bar_output, lv_color_hex(state->output_clip ? UI_COLOR_RED : UI_COLOR_GREEN), LV_PART_INDICATOR);
    lv_label_set_text(s_label_output_clip, state->output_clip ? "CLIP" : "");
    ui_param_slider_refresh(&s_home_sliders[0], state->params[PARAM_DRIVE]);
    ui_param_slider_refresh(&s_home_sliders[1], state->params[PARAM_TONE]);
    ui_param_slider_refresh(&s_home_sliders[2], state->params[PARAM_LEVEL]);
}

static void update_params(const ui_state_t *state)
{
    for (int i = 0; i < UI_PARAM_ROWS; ++i) {
        if (s_param_sliders[i].slider && s_param_sliders[i].param_id >= 0 && s_param_sliders[i].param_id < PARAM_COUNT) {
            ui_param_slider_refresh(&s_param_sliders[i], state->params[s_param_sliders[i].param_id]);
        }
    }
}

static void update_chain(const ui_state_t *state)
{
    ui_param_slider_refresh(&s_mode_sliders[0], state->params[PARAM_CLIP_MODE]);
    ui_param_slider_refresh(&s_mode_sliders[1], state->params[PARAM_CAB_ENABLE]);
    ui_param_slider_refresh(&s_mode_sliders[2], state->params[PARAM_LIMITER_ENABLE]);
}

static void update_tools(const ui_state_t *state)
{
    (void)state;
}

static void update_tuner(const ui_state_t *state)
{
    if (s_tuner_note_label) {
        lv_label_set_text(s_tuner_note_label, state->tuner_note[0] ? state->tuner_note : "--");
    }
    if (s_tuner_freq_label) {
        char text[64];
        snprintf(text, sizeof(text), "%.1f Hz", state->tuner_freq);
        lv_label_set_text(s_tuner_freq_label, text);
    }
    if (s_tuner_cents_label) {
        char text[64];
        snprintf(text, sizeof(text), "Cents %.1f   Confidence %.2f", state->tuner_cents, state->tuner_confidence);
        lv_label_set_text(s_tuner_cents_label, text);
    }
    if (s_tuner_status_label) {
        lv_label_set_text(s_tuner_status_label, tuner_status(state->tuner_cents, state->tuner_confidence));
    }
    if (s_tuner_bar) {
        int cents = (int)state->tuner_cents;
        if (cents < -50) cents = -50;
        if (cents > 50)  cents = 50;
        lv_bar_set_value(s_tuner_bar, cents, LV_ANIM_OFF);
    }
}

static void update_metronome(const ui_state_t *state)
{
    (void)state;
}

static void update_presets(const ui_state_t *state)
{
    (void)state;
}
static bool ui_update_current_page(const ui_state_t *state)
{
    switch (state->page) {
    case UI_PAGE_HOME:
        if (s_label_preset && s_label_clip_mode && s_bar_input && s_bar_output) {
            update_home(state);
        }
        break;
    case UI_PAGE_PARAMS:
        update_params(state);
        break;
    case UI_PAGE_CHAIN:
        update_chain(state);
        break;
    case UI_PAGE_TOOLS:
        update_tools(state);
        break;
    case UI_PAGE_TUNER:
        update_tuner(state);
        break;
    case UI_PAGE_METRONOME:
        update_metronome(state);
        break;
    case UI_PAGE_PRESETS:
        update_presets(state);
        break;
    default:
        break;
    }
    return true;
}
static void render_params(const ui_state_t *state)
{
    title(s_header_area, "PARAMS");

    /* group label */
    char text[128];
    snprintf(text, sizeof(text), "Group: %s", fx_param_group_name(state->selected_group));
    label_at(s_content_area, text, UI_MARGIN_X + 8, 8, 430, 28);

    /* count how many params belong to this group */
    int group_count = 0;
    for (int i = 0; i < PARAM_COUNT; ++i) {
        if (fx_param_get_group((fx_param_id_t)i) == state->selected_group) {
            group_count++;
        }
    }
    if (group_count == 0) group_count = 1;

    /* list panel — height sized to content, NO internal scroll (content_area scrolls) */
    const int row_h = 82;   /* 78 px slider + 4 px gap */
    const int list_y = 44;
    const int list_w = 620;
    const int list_h = 14 + group_count * row_h;

    lv_obj_t *list = panel(s_content_area, UI_MARGIN_X + 8, list_y, list_w, list_h, UI_COLOR_PANEL);

    int row = 0;
    for (int i = 0; i < PARAM_COUNT && row < UI_PARAM_ROWS; ++i) {
        fx_param_id_t param_id = (fx_param_id_t)i;
        if (fx_param_get_group(param_id) != state->selected_group) {
            continue;
        }
        int y = 14 + row * row_h;
        ui_param_slider_create(list, &s_param_sliders[row], param_id,
                               state->params[param_id], 18, y, list_w - 36, 78);
        if (param_id == state->selected_param) {
            lv_obj_set_style_bg_color(s_param_sliders[row].container, lv_color_hex(UI_COLOR_BLUE), 0);
            lv_obj_scroll_to_view(s_param_sliders[row].container, LV_ANIM_OFF);
        }
        row++;
    }
    if (row == 0) {
        label_at(list, "No parameters in this group", 20, 30, 360, 30);
    }

    /* right-side buttons */
    int btn_x = UI_MARGIN_X + 8 + list_w + UI_GAP_X;  /* 24+8+620+16 = 668 */
    int btn_w = 150;
    int btn_h = UI_BTN_H;
    int gap = 10;
    button_at(s_content_area, "Prev Group", btn_x, list_y,           btn_w, btn_h, INPUT_EVENT_PARAM_PREV_GROUP);
    button_at(s_content_area, "Next Group", btn_x + btn_w + gap, list_y, btn_w, btn_h, INPUT_EVENT_PARAM_NEXT_GROUP);
    button_at(s_content_area, "Prev Param", btn_x, list_y + btn_h + gap,           btn_w, btn_h, INPUT_EVENT_PARAM_PREV);
    button_at(s_content_area, "Next Param", btn_x + btn_w + gap, list_y + btn_h + gap, btn_w, btn_h, INPUT_EVENT_PARAM_NEXT);
    button_at(s_content_area, "Value -",   btn_x, list_y + 2 * (btn_h + gap),           btn_w, btn_h, INPUT_EVENT_PARAM_VALUE_DEC);
    button_at(s_content_area, "Value +",   btn_x + btn_w + gap, list_y + 2 * (btn_h + gap), btn_w, btn_h, INPUT_EVENT_PARAM_VALUE_INC);
}

static void render_chain(const ui_state_t *state)
{
    title(s_header_area, "CHAIN");

    /* ---- subtitle in content_area (not header) ---- */
    char header_text[96];
    snprintf(header_text, sizeof(header_text), "Selected: %s     Status: %s",
             node_name(state->selected_node),
             state->node_enabled[state->selected_node] ? "ON" : "OFF");
    label_at(s_content_area, header_text, UI_MARGIN_X, 8, UI_SCREEN_W - UI_MARGIN_X * 2, 24);

    /* ---- left side: FX node grid (2 cols, no internal scroll) ---- */
    const int cols = 2;
    const int card_w = 292;
    const int card_h = UI_CARD_H;            /* 58 */
    const int gap_x = 18;
    const int grid_y = 40;
    const int grid_w = card_w * cols + gap_x * (cols - 1) + 32;  /* 634 */
    const int rows = (FX_NODE_COUNT + cols - 1) / cols;          /* 6 */
    const int grid_h = 16 + rows * (card_h + UI_GAP_Y);          /* 16 + 6*72 = 448 */

    lv_obj_t *grid = panel(s_content_area, UI_MARGIN_X, grid_y, grid_w, grid_h, UI_COLOR_PANEL);

    for (int i = 0; i < FX_NODE_COUNT; ++i) {
        int col = i % cols;
        int row = i / cols;
        int x = 16 + col * (card_w + gap_x);
        int y = 16 + row * (card_h + UI_GAP_Y);
        bool enabled = state->node_enabled[i];
        uint32_t color = enabled ? UI_COLOR_PANEL_2 : UI_COLOR_DISABLED;
        if (i == state->selected_node) {
            color = UI_COLOR_BLUE;
        }
        lv_obj_t *card = panel(grid, x, y, card_w, card_h, color);
        if (i == state->selected_node) {
            lv_obj_set_style_border_width(card, 2, 0);
            lv_obj_set_style_border_color(card, lv_color_hex(UI_COLOR_TEXT), 0);
            lv_obj_scroll_to_view(card, LV_ANIM_OFF);
        }
        input_event_t ev = node_select_event((uint8_t)i);
        if (ev != INPUT_EVENT_NONE) {
            lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(card, touch_button_cb, LV_EVENT_CLICKED, (void *)(intptr_t)ev);
        }
        char text[64];
        if (i == FX_NODE_COMPRESSOR) {
            snprintf(text, sizeof(text), "%s  N/A", node_name((uint8_t)i));
        } else {
            snprintf(text, sizeof(text), "%s  %s", node_name((uint8_t)i), enabled ? "ON" : "OFF");
        }
        lv_obj_t *label = ui_create_cn_label(card, text);
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_set_width(label, card_w - 12);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(label);
        lv_obj_set_style_text_color(label, lv_color_hex(enabled ? UI_COLOR_TEXT : UI_COLOR_MUTED), 0);
    }

    /* ---- right side: param sliders + buttons ---- */
    int right_x = UI_MARGIN_X + grid_w + UI_GAP_X;     /* 24+634+16 = 674 */
    int right_w = UI_SCREEN_W - right_x - UI_MARGIN_X;  /* 1024-674-24 = 326 */

    lv_obj_t *param_panel = panel(s_content_area, right_x, grid_y, right_w, 300, UI_COLOR_PANEL);
    ui_param_slider_create(param_panel, &s_mode_sliders[0], PARAM_CLIP_MODE,
                           state->params[PARAM_CLIP_MODE], 14, 14, right_w - 28, 78);
    ui_param_slider_create(param_panel, &s_mode_sliders[1], PARAM_CAB_ENABLE,
                           state->params[PARAM_CAB_ENABLE], 14, 108, right_w - 28, 78);
    ui_param_slider_create(param_panel, &s_mode_sliders[2], PARAM_LIMITER_ENABLE,
                           state->params[PARAM_LIMITER_ENABLE], 14, 202, right_w - 28, 78);

    int btn_y = grid_y + 300 + UI_GAP_Y;               /* 40+300+14=354 */
    int half_w = right_w / 2 - 4;                      /* 159 */
    button_at(s_content_area, "Prev",   right_x,           btn_y, half_w, UI_SMALL_BTN_H, INPUT_EVENT_CHAIN_PREV_NODE);
    button_at(s_content_area, "Next",   right_x + half_w + 8, btn_y, half_w, UI_SMALL_BTN_H, INPUT_EVENT_CHAIN_NEXT_NODE);
    button_at(s_content_area, "ON/OFF", right_x,           btn_y + UI_SMALL_BTN_H + 8, half_w, UI_SMALL_BTN_H, INPUT_EVENT_CHAIN_TOGGLE_NODE);
    button_at(s_content_area, "Params", right_x + half_w + 8, btn_y + UI_SMALL_BTN_H + 8, half_w, UI_SMALL_BTN_H, INPUT_EVENT_CHAIN_NODE_PARAMS);
}

static void render_tools(const ui_state_t *state)
{
    (void)state;
    title(s_header_area, "TOOLS");

    const int panel_w = 600;
    int px = (UI_SCREEN_W - panel_w) / 2;
    int py = (UI_CONTENT_H - 320) / 2;
    lv_obj_t *p = panel(s_content_area, px, py, panel_w, 320, UI_COLOR_PANEL);

    int bx = (panel_w - 460) / 2;
    button_at(p, "Tuner",     bx,                 40, 200, UI_BTN_H, INPUT_EVENT_PAGE_TUNER);
    button_at(p, "Metro",     bx + 260,           40, 200, UI_BTN_H, INPUT_EVENT_PAGE_METRONOME);
    button_at(p, "Tap Tempo", bx + 30,           150, 400, UI_BTN_H, INPUT_EVENT_TOUCH_TAP);
}

static void render_tuner(const ui_state_t *state)
{
    title(s_header_area, "TUNER");

    const int panel_w = 700;
    int px = (UI_SCREEN_W - panel_w) / 2;
    int py = (UI_CONTENT_H - 380) / 2;
    if (py < 8) py = 8;
    lv_obj_t *p = panel(s_content_area, px, py, panel_w, 380, UI_COLOR_PANEL);

    char text[128];
    snprintf(text, sizeof(text), "%s", state->tuner_note[0] ? state->tuner_note : "--");
    s_tuner_note_label = label_at(p, text, 270, 20, 160, 64);
    lv_obj_set_style_text_color(s_tuner_note_label, lv_color_hex(0xFFFFFF), 0);

    snprintf(text, sizeof(text), "%.1f Hz", state->tuner_freq);
    s_tuner_freq_label = label_at(p, text, 270, 94, 220, 28);

    snprintf(text, sizeof(text), "Cents %.1f   Confidence %.2f", state->tuner_cents, state->tuner_confidence);
    s_tuner_cents_label = label_at(p, text, 170, 136, 360, 28);

    s_tuner_status_label = label_at(p, tuner_status(state->tuner_cents, state->tuner_confidence),
                                    (panel_w - 120) / 2, 176, 120, 28);

    s_tuner_bar = lv_bar_create(p);
    lv_obj_set_pos(s_tuner_bar, 120, 224);
    lv_obj_set_size(s_tuner_bar, 460, 24);
    lv_bar_set_range(s_tuner_bar, -50, 50);
    int cents = (int)state->tuner_cents;
    if (cents < -50) cents = -50;
    if (cents > 50)  cents = 50;
    lv_bar_set_value(s_tuner_bar, cents, LV_ANIM_OFF);

    label_at(p, "-50", 76, 222, 50, 28);
    label_at(p, "0",   330, 258, 40, 28);
    label_at(p, "+50", 584, 222, 50, 28);
}

static void render_metronome(const ui_state_t *state)
{
    title(s_header_area, "METRO");

    const int panel_w = 700;
    int px = (UI_SCREEN_W - panel_w) / 2;
    int py = (UI_CONTENT_H - 350) / 2;
    if (py < 8) py = 8;
    lv_obj_t *p = panel(s_content_area, px, py, panel_w, 350, UI_COLOR_PANEL);

    char text[128];
    snprintf(text, sizeof(text), "Enabled: %s", state->metronome_enabled ? "ON" : "OFF");
    label_at(p, text, 30, 24, 240, 28);
    snprintf(text, sizeof(text), "BPM %.1f", state->bpm);
    label_at(p, text, 30, 72, 180, 28);
    snprintf(text, sizeof(text), "Beats %d", state->metronome_beats);
    label_at(p, text, 30, 120, 180, 28);
    snprintf(text, sizeof(text), "Volume %.2f", state->metronome_volume);
    label_at(p, text, 30, 168, 220, 28);

    button_at(p, state->metronome_enabled ? "Metro ON" : "Metro OFF",
              330, 18, 140, UI_SMALL_BTN_H, INPUT_EVENT_METRO_TOGGLE);
    button_at(p, "BPM -", 330, 72, 140, UI_SMALL_BTN_H, INPUT_EVENT_METRO_BPM_DEC);
    button_at(p, "BPM +", 500, 72, 140, UI_SMALL_BTN_H, INPUT_EVENT_METRO_BPM_INC);
    button_at(p, "Beat -", 330, 126, 140, UI_SMALL_BTN_H, INPUT_EVENT_METRO_BEAT_DEC);
    button_at(p, "Beat +", 500, 126, 140, UI_SMALL_BTN_H, INPUT_EVENT_METRO_BEAT_INC);
    button_at(p, "Vol -",  330, 180, 140, UI_SMALL_BTN_H, INPUT_EVENT_METRO_VOLUME_DEC);
    button_at(p, "Vol +",  500, 180, 140, UI_SMALL_BTN_H, INPUT_EVENT_METRO_VOLUME_INC);
    button_at(p, "Tap",    415, 240, 140, UI_SMALL_BTN_H, INPUT_EVENT_TOUCH_TAP);
}

static void render_presets(const ui_state_t *state)
{
    title(s_header_area, "PRESET");

    const int panel_w = 540;
    const int right_w = 170;
    int px = (UI_SCREEN_W - panel_w - UI_GAP_X - right_w) / 2;
    int py = 8;
    int right_x = px + panel_w + UI_GAP_X;

    lv_obj_t *p = panel(s_content_area, px, py, panel_w, 410, UI_COLOR_PANEL);

    for (int i = 0; i < UI_PRESET_ROWS; ++i) {
        int slot = (int)state->preset_slot - 3 + i;
        while (slot < 0) slot += PRESET_SLOT_COUNT;
        while (slot >= PRESET_SLOT_COUNT) slot -= PRESET_SLOT_COUNT;
        char text[96];
        const char *name = slot == state->preset_slot ? state->preset_name : preset_storage_default_name((uint8_t)slot);
        if (!name) {
            snprintf(text, sizeof(text), "%c %02d Slot %02d", slot == state->preset_slot ? '>' : ' ', slot + 1, slot + 1);
        } else {
            snprintf(text, sizeof(text), "%c %02d %s", slot == state->preset_slot ? '>' : ' ', slot + 1, name);
        }
        lv_obj_t *row = panel(p, 18, 18 + i * 46, panel_w - 40, 38,
                              slot == state->preset_slot ? UI_COLOR_BLUE : UI_COLOR_PANEL_2);
        if (slot == state->preset_slot) {
            lv_obj_set_style_border_width(row, 2, 0);
            lv_obj_set_style_border_color(row, lv_color_hex(UI_COLOR_TEXT), 0);
        }
        label_at(row, text, 10, 5, panel_w - 60, 28);
    }

    button_at(s_content_area, "Prev Slot", right_x, py + 62,       right_w, 48, INPUT_EVENT_TOUCH_PRESET_PREV);
    button_at(s_content_area, "Next Slot", right_x, py + 126,      right_w, 48, INPUT_EVENT_TOUCH_PRESET_NEXT);
    button_at(s_content_area, "Load",      right_x, py + 190,      right_w, 48, INPUT_EVENT_TOUCH_PRESET_LOAD);
    button_at(s_content_area, "Save",      right_x, py + 254,      right_w, 48, INPUT_EVENT_TOUCH_PRESET_SAVE);
    if (state->preset_notice[0]) {
        lv_obj_t *notice = label_at(s_content_area, state->preset_notice, right_x, py + 314, right_w, 28);
        lv_obj_set_style_text_color(notice, lv_color_hex(UI_COLOR_GREEN), 0);
    }
}

static bool page_rebuild_needed(const ui_state_t *state)
{
    if (!s_has_state) {
        return true;
    }
    if (state->page != s_last_state.page) {
        return true;
    }

    switch (state->page) {
    case UI_PAGE_PARAMS:
        return state->selected_group != s_last_state.selected_group ||
               state->selected_param != s_last_state.selected_param;
    case UI_PAGE_CHAIN:
        if (state->selected_node != s_last_state.selected_node) {
            return true;
        }
        for (int i = 0; i < FX_NODE_COUNT; ++i) {
            if (state->node_enabled[i] != s_last_state.node_enabled[i]) {
                return true;
            }
        }
        return false;
    case UI_PAGE_PRESETS:
        return state->preset_slot != s_last_state.preset_slot ||
               strncmp(state->preset_name, s_last_state.preset_name, sizeof(state->preset_name)) != 0 ||
               strncmp(state->preset_notice, s_last_state.preset_notice, sizeof(state->preset_notice)) != 0;
    case UI_PAGE_METRONOME:
        return state->metronome_enabled != s_last_state.metronome_enabled ||
               state->metronome_beats != s_last_state.metronome_beats ||
               fabsf(state->bpm - s_last_state.bpm) > 0.01f ||
               fabsf(state->metronome_volume - s_last_state.metronome_volume) > 0.001f;
    case UI_PAGE_TUNER:
        return strncmp(state->tuner_note, s_last_state.tuner_note, sizeof(state->tuner_note)) != 0;
    default:
        return false;
    }
}

static bool state_changed_enough(const ui_state_t *state)
{
    if (!s_has_state) return true;
    /* tuner needs continuous refresh for smooth needle/display */
    if (state->page == UI_PAGE_TUNER) return true;
    if (state->page != s_last_state.page || state->mode != s_last_state.mode || state->preset_slot != s_last_state.preset_slot ||
        state->selected_group != s_last_state.selected_group || state->selected_param != s_last_state.selected_param ||
        state->selected_node != s_last_state.selected_node || state->bpm != s_last_state.bpm ||
        state->metronome_enabled != s_last_state.metronome_enabled) {
        return true;
    }
    if (strncmp(state->preset_name, s_last_state.preset_name, sizeof(state->preset_name)) != 0 ||
        strncmp(state->tuner_note, s_last_state.tuner_note, sizeof(state->tuner_note)) != 0) {
        return true;
    }
    if (fabsf(state->input_peak_db - s_last_state.input_peak_db) > 1.0f ||
        fabsf(state->output_peak_db - s_last_state.output_peak_db) > 1.0f ||
        fabsf(state->tuner_freq - s_last_state.tuner_freq) > 0.1f ||
        fabsf(state->tuner_cents - s_last_state.tuner_cents) > 0.5f ||
        fabsf(state->tuner_confidence - s_last_state.tuner_confidence) > 0.02f) {
        return true;
    }
    if (state->input_clip != s_last_state.input_clip || state->output_clip != s_last_state.output_clip) {
        return true;
    }
    return false;
}

static void ui_render_lvgl(const ui_state_t *state)
{
    lv_obj_clean(s_header_area);
    lv_obj_clean(s_content_area);
    lv_obj_set_style_bg_color(s_screen, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_text_color(s_screen, lv_color_hex(UI_COLOR_TEXT), 0);
    lv_obj_scroll_to(s_content_area, 0, 0, LV_ANIM_OFF);
    switch (state->page) {
    case UI_PAGE_HOME: render_home(state); break;
    case UI_PAGE_PARAMS: render_params(state); break;
    case UI_PAGE_CHAIN: render_chain(state); break;
    case UI_PAGE_TOOLS: render_tools(state); break;
    case UI_PAGE_TUNER: render_tuner(state); break;
    case UI_PAGE_METRONOME: render_metronome(state); break;
    case UI_PAGE_PRESETS: render_presets(state); break;
    default: render_home(state); break;
    }
    bottom_nav(s_nav_area, state->page);
}

static void ui_update_log(const ui_state_t *state)
{
    ESP_LOGI(TAG, "PAGE:%s MODE:%s PRESET:%02u %s BPM:%.1f IN:%.1f OUT:%.1f",
             page_to_string(state->page), mode_to_short_string(state->mode), (unsigned)state->preset_slot + 1U,
             state->preset_name, state->bpm, state->input_peak_db, state->output_peak_db);
}

static void ui_create_lvgl(void)
{
    if (s_screen) {
        return;
    }
    ui_init_cn_font_style();
    s_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(s_screen, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(s_screen, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s_screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(s_screen, 0, 0);
    lv_obj_set_style_border_width(s_screen, 0, 0);

    s_header_area = lv_obj_create(s_screen);
    lv_obj_set_pos(s_header_area, 0, 0);
    lv_obj_set_size(s_header_area, UI_SCREEN_W, UI_HEADER_H);
    lv_obj_clear_flag(s_header_area, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_header_area, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(s_header_area, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_header_area, 0, 0);
    lv_obj_set_style_pad_all(s_header_area, 0, 0);

    s_content_area = lv_obj_create(s_screen);
    lv_obj_set_pos(s_content_area, 0, UI_HEADER_H);
    lv_obj_set_size(s_content_area, UI_SCREEN_W, UI_CONTENT_H);
    lv_obj_add_flag(s_content_area, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(s_content_area, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_content_area, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(s_content_area, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(s_content_area, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_content_area, 0, 0);
    lv_obj_set_style_pad_all(s_content_area, 0, 0);

    s_nav_area = lv_obj_create(s_screen);
    lv_obj_set_pos(s_nav_area, 0, UI_NAV_Y);
    lv_obj_set_size(s_nav_area, UI_SCREEN_W, UI_NAV_H);
    lv_obj_clear_flag(s_nav_area, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_nav_area, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_bg_opa(s_nav_area, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_nav_area, 0, 0);
    lv_obj_set_style_pad_all(s_nav_area, 0, 0);
    memset(s_nav_buttons, 0, sizeof(s_nav_buttons));

    lv_scr_load(s_screen);
}

void ui_manager_set_param_change_cb(ui_param_change_cb_t cb, void *user_data)
{
    s_param_change_cb = cb;
    s_param_change_user_data = user_data;
}

esp_err_t ui_manager_init(void)
{
    s_screen = NULL;
    s_header_area = NULL;
    s_content_area = NULL;
    s_nav_area = NULL;
    memset(s_nav_buttons, 0, sizeof(s_nav_buttons));
    memset(&s_last_state, 0, sizeof(s_last_state));
    s_has_state = false;
    s_last_refresh_us = 0;
    s_current_page = (ui_page_t)-1;
    s_page_built = false;

#if UI_ENABLE_P4_LCD
    if (board_support_display_ready()) {
        if (board_support_lvgl_lock()) {
            ui_create_lvgl();
            board_support_lvgl_unlock();
        } else {
            ESP_LOGW(TAG, "LVGL lock busy during init; will retry on update");
        }
        s_lvgl_ready = true;
        ESP_LOGI(TAG, "P4 Function EV Board LVGL UI ready");
        return ESP_OK;
    }
#endif

    s_lvgl_ready = false;
#if UI_ENABLE_LOG_FALLBACK
    ESP_LOGW(TAG, "Display not ready; using log UI fallback at %d Hz", UI_REFRESH_HZ);
    return ESP_OK;
#else
    return ESP_ERR_INVALID_STATE;
#endif
}

void ui_manager_show_boot(void)
{
    ESP_LOGI(TAG, "ESP32-P4 realtime audio distortion demo boot");
}

void ui_manager_show_error(const char *msg)
{
    ESP_LOGE(TAG, "UI error: %s", msg ? msg : "unknown");
}

void ui_manager_update(const ui_state_t *state)
{
    if (!state) {
        return;
    }

    int64_t now = esp_timer_get_time();
    int64_t min_period_us = 1000000LL / UI_REFRESH_HZ;
    bool page_changed = !s_page_built || state->page != s_current_page;
    bool state_changed = state_changed_enough(state);
    bool rebuild = page_changed || page_rebuild_needed(state);
    if ((now - s_last_refresh_us) < min_period_us && !page_changed && !state_changed && !rebuild) {
        return;
    }
    s_last_refresh_us = now;

    if (s_lvgl_ready && board_support_display_ready()) {
        if (!board_support_lvgl_lock()) {
            return;
        }
        if (!s_screen) {
            ui_create_lvgl();
        }
        if (rebuild) {
            ui_render_lvgl(state);
            s_current_page = state->page;
            s_page_built = true;
        } else {
            (void)ui_update_current_page(state);
        }
        board_support_lvgl_unlock();
    } else {
#if UI_ENABLE_LOG_FALLBACK
        ui_update_log(state);
#endif
    }

    s_last_state = *state;
    s_has_state = true;
}



































