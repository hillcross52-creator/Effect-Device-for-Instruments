#include "menu_model.h"

#define MODE_COUNT 4

static ui_screen_t s_screen;
static fx_param_id_t s_selected_param;
static int s_selected_index;
static bool s_editing_value;

static void select_next_param(int delta)
{
    int next = (int)s_selected_param + delta;
    if (next < 0) {
        next = PARAM_COUNT - 1;
    } else if (next >= PARAM_COUNT) {
        next = 0;
    }
    s_selected_param = (fx_param_id_t)next;
    s_selected_index = next;
}

void menu_model_init(void)
{
    s_screen = UI_SCREEN_HOME;
    s_selected_param = PARAM_DRIVE;
    s_selected_index = 0;
    s_editing_value = false;
}

void menu_model_handle_input(input_event_t event)
{
    if (event == INPUT_EVENT_NONE) {
        return;
    }

    if (event == INPUT_EVENT_TOUCH_BACK) {
        event = INPUT_EVENT_BACK_PRESS;
    } else if (event == INPUT_EVENT_TOUCH_CONFIRM) {
        event = INPUT_EVENT_ENCODER_PRESS;
    } else if (event == INPUT_EVENT_TOUCH_PARAM_PREV) {
        event = INPUT_EVENT_ENCODER_CCW;
    } else if (event == INPUT_EVENT_TOUCH_PARAM_NEXT) {
        event = INPUT_EVENT_ENCODER_CW;
    }

    if (event == INPUT_EVENT_BACK_PRESS) {
        if (s_screen == UI_SCREEN_PARAM_EDIT && s_editing_value) {
            s_editing_value = false;
        } else {
            s_screen = UI_SCREEN_HOME;
            s_editing_value = false;
        }
        return;
    }

    if (event == INPUT_EVENT_MODE_PRESS) {
        s_screen = UI_SCREEN_HOME;
        s_editing_value = false;
        return;
    }

    if (event == INPUT_EVENT_ENCODER_LONG_PRESS) {
        s_screen = UI_SCREEN_MODE_SELECT;
        s_editing_value = false;
        s_selected_index = 0;
        return;
    }

    switch (s_screen) {
    case UI_SCREEN_HOME:
        if (event == INPUT_EVENT_ENCODER_CW) {
            select_next_param(1);
        } else if (event == INPUT_EVENT_ENCODER_CCW) {
            select_next_param(-1);
        } else if (event == INPUT_EVENT_ENCODER_PRESS) {
            s_screen = UI_SCREEN_PARAM_EDIT;
            s_editing_value = false;
            s_selected_index = (int)s_selected_param;
        }
        break;
    case UI_SCREEN_MODE_SELECT:
        if (event == INPUT_EVENT_ENCODER_CW) {
            s_selected_index = (s_selected_index + 1) % MODE_COUNT;
        } else if (event == INPUT_EVENT_ENCODER_CCW) {
            s_selected_index = (s_selected_index + MODE_COUNT - 1) % MODE_COUNT;
        } else if (event == INPUT_EVENT_ENCODER_PRESS) {
            s_screen = UI_SCREEN_HOME;
        }
        break;
    case UI_SCREEN_PARAM_EDIT:
        if (!s_editing_value) {
            if (event == INPUT_EVENT_ENCODER_CW) {
                select_next_param(1);
            } else if (event == INPUT_EVENT_ENCODER_CCW) {
                select_next_param(-1);
            } else if (event == INPUT_EVENT_ENCODER_PRESS) {
                s_editing_value = true;
            }
            s_selected_index = (int)s_selected_param;
        } else if (event == INPUT_EVENT_ENCODER_PRESS) {
            s_editing_value = false;
        }
        break;
    default:
        s_screen = UI_SCREEN_HOME;
        s_editing_value = false;
        break;
    }
}

ui_screen_t menu_model_get_screen(void)
{
    return s_screen;
}

fx_param_id_t menu_model_get_selected_param(void)
{
    return s_selected_param;
}

int menu_model_get_selected_index(void)
{
    return s_selected_index;
}

bool menu_model_is_editing_value(void)
{
    return s_editing_value;
}

const fx_param_desc_t *menu_model_get_param_desc(fx_param_id_t param)
{
    if (param < 0 || param >= PARAM_COUNT) {
        return fx_param_get_desc(PARAM_DRIVE);
    }
    return fx_param_get_desc(param);
}

const fx_param_desc_t *menu_model_get_selected_param_desc(void)
{
    return menu_model_get_param_desc(s_selected_param);
}



