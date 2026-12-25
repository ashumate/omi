/*
 * OmiGOTCHI — main application (no-BT build)
 *
 * Threads: display (3Hz logo), audio (PDM stub),
 *          main (touch toggle, charging, social battery)
 */

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <string.h>

#include "display/display.h"
#include "audio.h"
#include "social_battery.h"

static K_THREAD_STACK_DEFINE(display_stack, 4096);
static K_THREAD_STACK_DEFINE(audio_stack,   3072);
static K_THREAD_STACK_DEFINE(main_stack,    4096);
static struct k_thread display_thread_data;
static struct k_thread audio_thread_data;
static struct k_thread main_thread_data;

typedef enum { MODE_IDLE, MODE_RECORDING, MODE_CHARGING } device_mode_t;
static device_mode_t current_mode = MODE_IDLE;

static void on_audio_data(const uint8_t *frame, size_t len)
{
	ARG_UNUSED(frame);
	ARG_UNUSED(len);
}
static void on_audio_state(audio_state_t state)
{
	ARG_UNUSED(state);
}
extern bool board_is_charging(void);

/* ---- Display thread ---- */
static void display_thread_entry(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1); ARG_UNUSED(p2); ARG_UNUSED(p3);
	int ret = display_init();
	if (ret) { printk("Display init failed: %d\n", ret); while (1) k_sleep(K_SECONDS(1)); }
	int dot = 0;
	while (1) {
		display_clear();
		display_draw_logo(dot);
		display_flush();
		k_sleep(K_MSEC(333));
		dot = (dot + 1) % 3;
	}
}

/* ---- Audio thread ---- */
static void audio_thread_entry(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1); ARG_UNUSED(p2); ARG_UNUSED(p3);
	audio_init(on_audio_data, on_audio_state);
	audio_start();
	while (1) {
		k_sleep(K_MSEC(100));
		if (current_mode != MODE_RECORDING) audio_stop();
	}
}

/* ---- Main thread ---- */
static void main_thread_entry(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1); ARG_UNUSED(p2); ARG_UNUSED(p3);
	printk("=== OmiGOTCHI starting ===\n");
	social_battery_init();
	social_battery_set_mode(false, false);
	while (1) {
		touch_event_t touch;
		if (touch_poll(&touch) == 0 && touch.touched) {
			printk("Touch: x=%d, y=%d\n", touch.x, touch.y);
			current_mode = (current_mode == MODE_RECORDING) ? MODE_IDLE : MODE_RECORDING;
		}
		if (board_is_charging()) current_mode = MODE_CHARGING;
		else if (current_mode == MODE_CHARGING) current_mode = MODE_IDLE;
		social_battery_set_mode(current_mode == MODE_RECORDING,
		                        current_mode == MODE_CHARGING);
		update_social_battery();
		k_sleep(K_MSEC(100));
	}
}

int main(void)
{
	printk("OmiGOTCHI v1.0.0 (no-BT)\n");
	k_thread_create(&display_thread_data, display_stack, 4096,
		(k_thread_entry_t)display_thread_entry, NULL, NULL, NULL,
		K_PRIO_COOP(4), 0, K_FOREVER);
	k_thread_start(&display_thread_data);
	k_thread_create(&audio_thread_data, audio_stack, 3072,
		(k_thread_entry_t)audio_thread_entry, NULL, NULL, NULL,
		K_PRIO_COOP(5), 0, K_FOREVER);
	k_thread_start(&audio_thread_data);
	k_thread_create(&main_thread_data, main_stack, 4096,
		(k_thread_entry_t)main_thread_entry, NULL, NULL, NULL,
		K_PRIO_COOP(3), 0, K_FOREVER);
	k_thread_start(&main_thread_data);
	printk("All threads started\n");
	return 0;
}
