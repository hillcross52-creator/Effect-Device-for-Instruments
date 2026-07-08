# ESP32-P4 Realtime Audio Distortion Demo

ESP-IDF 5.x prototype for a realtime audio DSP distortion demo on the ESP32-P4 Function EV Board with the onboard ES8311 codec and LVGL touch UI.

This project demonstrates realtime audio effect processing on ESP32-P4. Demo input can come from the onboard microphone path, a safe external audio source, a phone/computer playback signal, test tone audio, or a future codec line-in path. The current version is not a high-impedance electric guitar pickup input device and does not include a dedicated guitar analog front end, pickup impedance matching, JFET buffer, instrument input protection, or pedal hardware.

The DSP goal is to demonstrate guitar-like distortion effects in software: Input Gain, Drive, Tone, Level, clipping Mode, Cab EQ, Limiter, Bypass, and Preset save/load.

Default platform:

- ESP32-P4 Function EV Board
- Official BSP component: `espressif/esp32_p4_function_ev_board` `^5.2.3`
- 7-inch 1024x600 MIPI-DSI capacitive touch LCD
- GT911 touch controller, registered through BSP/LVGL
- Onboard ES8311 audio codec
- LVGL UI

## Audio Target Chain

The realtime DSP chain is fixed for stability:

```text
Input -> Input Gain -> DC Blocker -> Noise Gate -> Pre-EQ -> Drive Gain -> Clipper -> Post-EQ/Tone -> Cab EQ -> Output Level -> Limiter -> Output
```

Noise Gate defaults off. Limiter defaults on. Cab EQ is a lightweight biquad approximation, not a long FIR cabinet impulse response.

Bypass keeps the audio path simple and clean:

```text
Input -> minimal safe processing -> Output
```

## Distortion Controls

Main demo controls:

- Input: -24 dB to +24 dB
- Drive: 0 to 100, mapped internally to 0 dB to +48 dB
- Tone: 0 to 100, mapped to a post low-pass range of 3.2 kHz to 8 kHz
- Level: 0 to 100, mapped internally to -30 dB to +6 dB
- Mode: Clean Boost, Soft Clip, Hard Clip, Asymmetric, Fuzz
- Cab: off/on
- Limiter: off/on, default on
- Gate: off/on, default off

All realtime continuous controls use target/current smoothing in the DSP path. UI events go through the command queue and do not directly modify DSP structs.

## Factory Presets

The default demo presets are:

1. Clean
2. Warm OD
3. Crunch
4. Hard Dist
5. Fuzz

Preset storage version is bumped when the parameter structure changes so stale blobs fall back to compatible defaults.

## UI And Touch

The LVGL UI includes large draggable sliders for the most important demo parameters:

- Home page: preset, bypass status, input/output meters, clip indicator, current mode, Drive/Tone/Level sliders
- Params page: grouped parameter sliders with the existing button controls preserved
- Chain/Mode page: mode and module controls
- Presets page: load/save slots

Slider callbacks post parameter target updates through `fx_command_post_set_param()`. The audio task consumes commands at block boundaries.

## Project Structure

- `main/`: ESP-IDF application entry component. `app_main.c` owns app startup, audio/control tasks, UI state assembly, and high-level orchestration.
- `components/`: ESP-IDF functional components.
  - `components/app_core`: shared app types, FX parameters, command queue, and tap tempo helpers.
  - `components/board_config`: board pin and peripheral configuration headers.
  - `components/board_support`: BSP adapter for LCD, LVGL, touch, and audio board support.
  - `components/audio_i2s`: low-latency I2S read/write stream.
  - `components/audio_codec_es8311`: ES8311 codec driver wrapper.
  - `components/dsp_effects`: DSP algorithms, distortion, biquad EQ, Cab EQ, modulation/delay, and effect chain.
  - `components/input_control`: touch/button/encoder event queue and input abstraction.
  - `components/metronome`: metronome state and click generation.
  - `components/tuner`: tuner analysis logic.
  - `components/pedal_control`: pedal/footswitch control support.
  - `components/storage`: NVS preset storage.
  - `components/ui`: LVGL UI, menu model, compiled UI font source, sliders, pages, and touch controls.
  - `components/voice_prompt`: XiaoZhi/TTS prompt abstraction.
- `assets/`: fonts, IR files, presets, images, and audio sample resources that are not currently compiled as ESP-IDF components.
- `docs/`: requirements, notes, debug records, and manual test documentation.
- `tools/`: host-side helper scripts for build, flash, and asset conversion workflows.
- `tests/`: host, unit, and integration test code when added.
- `archive/`: old versions, old documents, raw uploads, and unknown-purpose files retained for history. Files in `archive/` are preserved only and do not participate in the normal build.
- `managed_components/`: ESP-IDF managed dependencies. Do not reorganize dependency internals manually.

## Demo Input Suggestions

For the clearest demo, use clean guitar audio as the source and compare Drive, Tone, and Mode changes. Single notes, chords, power chords, and palm mute clips make the distortion differences easy to hear. Ordinary songs can also be used, but distortion will clip vocals and accompaniment together, so the result is less direct as a guitar-effect demonstration.

## Realtime Task Split

`audio_task` only performs:

- I2S read
- `TEST_TONE`, passthrough, bypass, or DSP processing
- input/output peak calculation
- I2S write

It does not call LVGL, touch, voice prompt, NVS writes, blocking operations, dynamic allocation, or per-buffer logs.

`control_task` performs:

- `input_control_poll()`
- mode switching
- parameter updates through the command queue
- preset load/save
- UI state assembly
- `ui_manager_update()`

## Build

```sh
idf.py set-target esp32p4
idf.py menuconfig
idf.py build
idf.py flash monitor
```

## Troubleshooting

Audio but no effect:

- Confirm current mode is `EFFECT`.
- Move the Drive slider and switch Mode between Clean, Soft, Hard, Asymmetric, and Fuzz.
- Confirm Cab and Limiter are enabled for the demo presets.

Pops or glitches:

- Keep UI work out of `audio_task`.
- Keep parameter changes on target/current smoothing.
- Reduce audio block size only after stable bring-up.

Input too loud or distorted before DSP:

- Reduce the external audio source level.
- Use a safe codec/audio input path within the ES8311 input range.
- Do not connect an instrument pickup directly to the board microphone input or ESP32-P4 GPIO.
