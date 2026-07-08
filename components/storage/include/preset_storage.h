#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "fx_params.h"

#define PRESET_VERSION 5
#define PRESET_SLOT_COUNT 16
#define PRESET_NAME_LEN 24
#define PRESET_MAGIC 0x47584658

typedef struct {
    uint32_t magic;
    uint32_t version;
    char name[PRESET_NAME_LEN];
    bool valid;
    bool bypass;
    float params[PARAM_COUNT];
    uint32_t crc32;
} preset_data_t;

typedef struct {
    uint8_t slot;
    bool valid;
    char name[PRESET_NAME_LEN];
} preset_summary_t;

esp_err_t preset_storage_init(void);
esp_err_t preset_storage_save_slot(uint8_t slot, const preset_data_t *preset);
esp_err_t preset_storage_load_slot(uint8_t slot, preset_data_t *preset);
esp_err_t preset_storage_delete_slot(uint8_t slot);
esp_err_t preset_storage_factory_default(uint8_t slot, preset_data_t *preset);
esp_err_t preset_storage_list(preset_summary_t *list, size_t max_count);
const char *preset_storage_default_name(uint8_t slot);

