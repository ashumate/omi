#pragma once

#include <zephyr/kernel.h>
#include <stdint.h>

// Audio capture settings
#define AUDIO_SAMPLE_RATE    16000   // 16kHz mono
#define AUDIO_FRAME_SIZE     960     // 60ms @ 16kHz = 960 samples
#define AUDIO_FRAME_BYTES    (AUDIO_FRAME_SIZE * 2)  // 16-bit samples = 1920 bytes

// Opus encoding settings
#define OPUS_FRAME_BYTES     960     // ~16Kbps Opus frame
#define OPUS_MAX_FRAME_BYTES 1276    // Max Opus frame size

// Audio state
typedef enum {
    AUDIO_IDLE,
    AUDIO_RECORDING,
    AUDIO_ENCODING
} audio_state_t;

// Audio callbacks
typedef void (*audio_data_cb_t)(const uint8_t *opus_frame, size_t len);
typedef void (*audio_state_cb_t)(audio_state_t state);

// Initialize audio capture
int audio_init(audio_data_cb_t data_cb, audio_state_cb_t state_cb);

// Start audio capture (PDM mic → Opus encode)
int audio_start(void);

// Stop audio capture
int audio_stop(void);

// Get current audio state
audio_state_t audio_get_state(void);

// Set recording mode
void audio_set_recording(bool recording);
