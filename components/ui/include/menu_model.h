#pragma once

#include <stdbool.h>
#include "input_control.h"
#include "fx_params.h"

typedef enum {
    UI_SCREEN_HOME = 0,
    UI_SCREEN_MODE_SELECT,
    UI_SCREEN_PARAM_EDIT
} ui_screen_t;

void menu_model_init(void);
void menu_model_handle_input(input_event_t event);
ui_screen_t menu_model_get_screen(void);
fx_param_id_t menu_model_get_selected_param(void);
int menu_model_get_selected_index(void);
bool menu_model_is_editing_value(void);
const fx_param_desc_t *menu_model_get_param_desc(fx_param_id_t param);
const fx_param_desc_t *menu_model_get_selected_param_desc(void);
