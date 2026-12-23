#include "audio.h"
#include <zephyr/drivers/pdm.h>
#include <zephyr/kernel.h>
#include <string.h>

// PDM microphone device (D0=CLK, D1=DATA)
#define PDM_DEV     "PDM_0"
#define PDM_CLK_PIN 0   // D0 = PDM CLK
#define PDM_DATA_PIN 1  // D1 = PDM DATA

// Opus encoder state (extern from omicore)
// opus_encoder_create, opus_encode, opus_encoder_destroy

static const struct device *pdm_dev;
static audio_data_cb_t audio_data_cb = NULL;
static audio_state_cb_t audio_state_cb = NULL;
static audio_state_t audio_state = AUDIO_IDLE;
static bool recording = false;

// Audio buffer: 16-bit PCM samples (60ms = 960 samples)
static int16_t pcm_buf[AUDIO_FRAME_SIZE];
static uint8_t opus_buf[OPUS_MAX_FRAME_BYTES];

// Audio capture callback from PDM driver
static void pdm_capture(const struct device *dev, const struct pdm_data_req *req, void *user_data)
{
    if (audio_state != AUDIO_RECORDING) return;
    
    // Get PCM samples from PDM DMA buffer
    // The PDM driver fills pcm_buf with 16-bit samples
    
    if (audio_data_cb && audio_state_cb) {
        // Encode PCM to Opus
        // opus_encode(encoder, pcm_buf, AUDIO_FRAME_SIZE, opus_buf, &encoded_len);
        
        // For now, just pass PCM (Opus integration is in omicore)
        audio_data_cb((const uint8_t *)pcm_buf, AUDIO_FRAME_BYTES);
        audio_state_cb(audio_state);
    }
}

int audio_init(audio_data_cb_t data_cb, audio_state_cb_t state_cb)
{
    audio_data_cb = data_cb;
    audio_state_cb = state_cb;
    
    pdm_dev = device_get_binding(PDM_DEV);
    if (!pdm_dev) {
        printk("Error: PDM device not found\n");
        return -ENODEV;
    }
    
    printk("Audio init: PDM mic ready\n");
    return 0;
}

int audio_start(void)
{
    if (!pdm_dev) return -ENODEV;
    
    // Configure PDM: 16kHz, 16-bit, mono
    struct pdm_config cfg = {
        .frequency = AUDIO_SAMPLE_RATE,
        .bits = PDM_BITS_16,
        .channels = 1,
        .edges = PDM_EDGE_LEFT,  // or PDM_EDGE_RIGHT depending on mic
    };
    
    int ret = pdm_configure(pdm_dev, &cfg);
    if (ret) return ret;
    
    // Set up DMA buffer for PCM samples
    struct pdm_data_req req = {
        .data = pcm_buf,
        .size = sizeof(pcm_buf),
        .callback = pdm_capture,
        .user_data = NULL,
    };
    
    ret = pdm_capture(pdm_dev, &req);
    if (ret) return ret;
    
    audio_state = AUDIO_RECORDING;
    if (audio_state_cb) audio_state_cb(audio_state);
    
    printk("Audio: recording started\n");
    return 0;
}

int audio_stop(void)
{
    if (pdm_dev) {
        pdm_stop(pdm_dev);
    }
    
    audio_state = AUDIO_IDLE;
    if (audio_state_cb) audio_state_cb(audio_state);
    
    printk("Audio: recording stopped\n");
    return 0;
}

audio_state_t audio_get_state(void)
{
    return audio_state;
}

void audio_set_recording(bool rec)
{
    recording = rec;
    if (rec && audio_state != AUDIO_RECORDING) {
        audio_start();
    } else if (!rec && audio_state == AUDIO_RECORDING) {
        audio_stop();
    }
}
