#include "preset_storage.h"

#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "nvs.h"
#include "nvs_flash.h"

#define PRESET_NAMESPACE "guitar_fx"

static nvs_handle_t s_nvs;
static bool s_open;

static uint32_t preset_crc32_update(uint32_t crc, const uint8_t *data, size_t len)
{
    crc = ~crc;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) {
            uint32_t mask = 0U - (crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }
    return ~crc;
}

static uint32_t preset_compute_crc(const preset_data_t *preset)
{
    return preset_crc32_update(0U, (const uint8_t *)preset, offsetof(preset_data_t, crc32));
}

static bool preset_slot_valid(uint8_t slot)
{
    return slot < PRESET_SLOT_COUNT;
}

static void preset_key(uint8_t slot, char *key, size_t key_len)
{
    snprintf(key, key_len, "preset_%02u", (unsigned)slot);
}

static void preset_strip_slot_prefix(char *name)
{
    if (!name || strncmp(name, "Slot ", 5) != 0) {
        return;
    }
    char *p = name + 5;
    if (p[0] < '0' || p[0] > '9' || p[1] < '0' || p[1] > '9' || p[2] != ' ') {
        return;
    }
    memmove(name, p + 3, strlen(p + 3) + 1U);
}


const char *preset_storage_default_name(uint8_t slot)
{
    static const char *names[5] = {
        "Clean",
        "Warm OD",
        "Crunch",
        "Hard Dist",
        "Fuzz",
    };
    if (slot < 5U) {
        return names[slot];
    }
    return NULL;
}

static void preset_copy_default_name(uint8_t slot, char *name, size_t name_len)
{
    const char *default_name = preset_storage_default_name(slot);
    if (default_name) {
        strncpy(name, default_name, name_len - 1U);
    } else {
        snprintf(name, name_len, "Slot %02u", (unsigned)slot + 1U);
    }
    name[name_len - 1U] = '\0';
}

static void preset_finalize(preset_data_t *preset)
{
    preset->magic = PRESET_MAGIC;
    preset->version = PRESET_VERSION;
    preset->valid = true;
    preset->name[PRESET_NAME_LEN - 1U] = '\0';
    preset->crc32 = 0U;
    preset->crc32 = preset_compute_crc(preset);
}

esp_err_t preset_storage_init(void)
{
    esp_err_t err = nvs_open(PRESET_NAMESPACE, NVS_READWRITE, &s_nvs);
    if (err == ESP_OK) {
        s_open = true;
    }
    return err;
}

esp_err_t preset_storage_factory_default(uint8_t slot, preset_data_t *preset)
{
    if (!preset_slot_valid(slot) || !preset) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(preset, 0, sizeof(*preset));
    preset_copy_default_name(slot, preset->name, sizeof(preset->name));
    preset->bypass = false;
    for (int i = 0; i < PARAM_COUNT; ++i) {
        const fx_param_desc_t *desc = fx_param_get_desc((fx_param_id_t)i);
        preset->params[i] = desc->default_value;
    }
    switch (slot) {
    case 0:
        preset->params[PARAM_CLIP_MODE] = 0.0f;
        preset->params[PARAM_DRIVE] = 0.0f;
        preset->params[PARAM_TONE] = 60.0f;
        preset->params[PARAM_LEVEL] = 80.0f;
        preset->params[PARAM_CAB_ENABLE] = 0.0f;
        preset->params[PARAM_LIMITER_ENABLE] = 1.0f;
        break;
    case 1:
        preset->params[PARAM_CLIP_MODE] = 1.0f;
        preset->params[PARAM_DRIVE] = 35.0f;
        preset->params[PARAM_TONE] = 45.0f;
        preset->params[PARAM_LEVEL] = 65.0f;
        preset->params[PARAM_CAB_ENABLE] = 1.0f;
        preset->params[PARAM_LIMITER_ENABLE] = 1.0f;
        break;
    case 2:
        preset->params[PARAM_CLIP_MODE] = 1.0f;
        preset->params[PARAM_DRIVE] = 55.0f;
        preset->params[PARAM_TONE] = 55.0f;
        preset->params[PARAM_LEVEL] = 60.0f;
        preset->params[PARAM_CAB_ENABLE] = 1.0f;
        preset->params[PARAM_LIMITER_ENABLE] = 1.0f;
        break;
    case 3:
        preset->params[PARAM_CLIP_MODE] = 2.0f;
        preset->params[PARAM_DRIVE] = 75.0f;
        preset->params[PARAM_TONE] = 45.0f;
        preset->params[PARAM_LEVEL] = 55.0f;
        preset->params[PARAM_CAB_ENABLE] = 1.0f;
        preset->params[PARAM_LIMITER_ENABLE] = 1.0f;
        break;
    case 4:
        preset->params[PARAM_CLIP_MODE] = 4.0f;
        preset->params[PARAM_DRIVE] = 90.0f;
        preset->params[PARAM_TONE] = 35.0f;
        preset->params[PARAM_LEVEL] = 50.0f;
        preset->params[PARAM_CAB_ENABLE] = 1.0f;
        preset->params[PARAM_LIMITER_ENABLE] = 1.0f;
        break;
    default:
        break;
    }    preset_finalize(preset);
    return ESP_OK;
}

esp_err_t preset_storage_save_slot(uint8_t slot, const preset_data_t *preset)
{
    if (!preset_slot_valid(slot) || !preset) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_open) {
        return ESP_ERR_INVALID_STATE;
    }

    preset_data_t data;
    memset(&data, 0, sizeof(data));
    strncpy(data.name, preset->name[0] ? preset->name : "Preset", sizeof(data.name) - 1U);
    data.bypass = preset->bypass;
    for (int i = 0; i < PARAM_COUNT; ++i) {
        const fx_param_desc_t *desc = fx_param_get_desc((fx_param_id_t)i);
        float value = preset->params[i];
        if (value < desc->min_value) {
            value = desc->min_value;
        } else if (value > desc->max_value) {
            value = desc->max_value;
        }
        data.params[i] = value;
    }
    preset_finalize(&data);

    char key[16];
    preset_key(slot, key, sizeof(key));
    esp_err_t err = nvs_set_blob(s_nvs, key, &data, sizeof(data));
    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }
    return err;
}

esp_err_t preset_storage_load_slot(uint8_t slot, preset_data_t *preset)
{
    if (!preset_slot_valid(slot) || !preset) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_open) {
        return ESP_ERR_INVALID_STATE;
    }

    char key[16];
    preset_key(slot, key, sizeof(key));
    size_t size = sizeof(*preset);
    esp_err_t err = nvs_get_blob(s_nvs, key, preset, &size);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        (void)preset_storage_factory_default(slot, preset);
        return ESP_ERR_NOT_FOUND;
    }
    if (err != ESP_OK) {
        return err;
    }
    if (size != sizeof(*preset) || preset->magic != PRESET_MAGIC || preset->version != PRESET_VERSION) {
        return preset_storage_factory_default(slot, preset);
    }

    uint32_t expected_crc = preset->crc32;
    preset->crc32 = 0U;
    uint32_t actual_crc = preset_compute_crc(preset);
    preset->crc32 = expected_crc;
    if (expected_crc != actual_crc) {
        return preset_storage_factory_default(slot, preset);
    }
    preset->name[PRESET_NAME_LEN - 1U] = '\0';
    preset_strip_slot_prefix(preset->name);
    return ESP_OK;
}

esp_err_t preset_storage_delete_slot(uint8_t slot)
{
    if (!preset_slot_valid(slot)) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_open) {
        return ESP_ERR_INVALID_STATE;
    }

    char key[16];
    preset_key(slot, key, sizeof(key));
    esp_err_t err = nvs_erase_key(s_nvs, key);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ESP_ERR_NOT_FOUND;
    }
    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }
    return err;
}

esp_err_t preset_storage_list(preset_summary_t *list, size_t max_count)
{
    if (!list) {
        return ESP_ERR_INVALID_ARG;
    }

    size_t count = max_count < PRESET_SLOT_COUNT ? max_count : PRESET_SLOT_COUNT;
    for (size_t i = 0; i < count; ++i) {
        preset_data_t preset;
        esp_err_t err = preset_storage_load_slot((uint8_t)i, &preset);
        list[i].slot = (uint8_t)i;
        list[i].valid = (err == ESP_OK) && preset.valid;
        strncpy(list[i].name, preset.name, sizeof(list[i].name) - 1U);
        list[i].name[sizeof(list[i].name) - 1U] = '\0';
    }
    return ESP_OK;
}

