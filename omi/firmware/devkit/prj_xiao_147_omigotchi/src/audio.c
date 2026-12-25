/*
 * OmiGOTCHI — Audio capture (PDM/DMIC stub)
 *
 * Zephyr 4.x uses the DMIC driver (zephyr/audio/dmic.h) instead of
 * the old PDM driver. The full implementation requires rewriting
 * audio.c to use the DMIC API. For now, this stub provides the
 * interface so the build succeeds.
 */

#include "audio.h"

#include <zephyr/kernel.h>
#include <string.h>

static audio_data_cb_t audio_data_cb = NULL;
static audio_state_cb_t audio_state_cb = NULL;
static audio_state_t audio_state = AUDIO_IDLE;
static bool recording = false;

int audio_init(audio_data_cb_t data_cb, audio_state_cb_t state_cb)
{
	audio_data_cb = data_cb;
	audio_state_cb = state_cb;

	printk("Audio init: stub (DMIC not yet implemented)\n");
	return 0;
}

int audio_start(void)
{
	if (!audio_data_cb || !audio_state_cb)
		return -EIO;

	audio_state = AUDIO_RECORDING;
	if (audio_state_cb) audio_state_cb(audio_state);

	printk("Audio: recording started (stub)\n");
	return 0;
}

int audio_stop(void)
{
	if (audio_state_cb) audio_state_cb(AUDIO_IDLE);

	audio_state = AUDIO_IDLE;
	printk("Audio: recording stopped (stub)\n");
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
