#include "fx_command.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#define FX_COMMAND_QUEUE_LENGTH 32

static QueueHandle_t s_fx_command_queue;

esp_err_t fx_command_queue_init(void)
{
    if (s_fx_command_queue) {
        return ESP_OK;
    }

    s_fx_command_queue = xQueueCreate(FX_COMMAND_QUEUE_LENGTH, sizeof(fx_command_t));
    return s_fx_command_queue ? ESP_OK : ESP_ERR_NO_MEM;
}

bool fx_command_post(const fx_command_t *cmd)
{
    if (!s_fx_command_queue || !cmd) {
        return false;
    }
    return xQueueSend(s_fx_command_queue, cmd, 0) == pdTRUE;
}

bool fx_command_receive(fx_command_t *cmd)
{
    if (!s_fx_command_queue || !cmd) {
        return false;
    }
    return xQueueReceive(s_fx_command_queue, cmd, 0) == pdTRUE;
}

bool fx_command_post_set_param(fx_param_id_t param, float value)
{
    fx_command_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.type = FX_CMD_SET_PARAM;
    cmd.data.set_param.param = param;
    cmd.data.set_param.value = value;
    return fx_command_post(&cmd);
}

bool fx_command_post_bypass(bool bypass)
{
    fx_command_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.type = FX_CMD_SET_BYPASS;
    cmd.data.set_bypass.bypass = bypass;
    return fx_command_post(&cmd);
}
bool fx_command_post_tap_tempo(float bpm)
{
    fx_command_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.type = FX_CMD_SET_TAP_TEMPO;
    cmd.data.set_tap_tempo.bpm = bpm;
    return fx_command_post(&cmd);
}

bool fx_command_post_metronome(bool enabled)
{
    fx_command_t cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.type = FX_CMD_SET_METRONOME;
    cmd.data.set_metronome.enabled = enabled;
    cmd.data.set_metronome.beats_per_bar = 4;
    cmd.data.set_metronome.volume = 0.5f;
    return fx_command_post(&cmd);
}
