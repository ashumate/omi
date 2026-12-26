/*
 * OmiGOTCHI — main application (no-BT build)
 *
 * Threads: display (3Hz logo), audio (PDM stub),
 *          main (touch toggle, charging, social battery, status)
 */

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/drivers/gpio.h>

#include "display/display.h"
#include "audio.h"
#include "social_battery.h"
#include "fault.h"

static K_THREAD_STACK_DEFINE(display_stack, 4096);
static K_THREAD_STACK_DEFINE(audio_stack,   3072);
static struct k_thread display_thread_data;
static struct k_thread audio_thread_data;

typedef enum { MODE_IDLE, MODE_RECORDING, MODE_CHARGING } device_mode_t;
static volatile device_mode_t current_mode = MODE_IDLE;
static volatile int display_status = -EINPROGRESS;

static const struct gpio_dt_spec alive_led = GPIO_DT_SPEC_GET(DT_ALIAS(led2), gpios);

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

	display_status = display_init();
	if (display_status) {
		printk("Display init failed: %d\n", display_status);
		return;
	}

	for (int dot = 0;; dot = (dot + 1) % 3) {
		display_draw_logo(dot);
		display_status = display_flush();
		k_sleep(K_MSEC(333));
	}
}

/* ---- Audio thread ---- */
static void audio_thread_entry(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1); ARG_UNUSED(p2); ARG_UNUSED(p3);
	audio_init(on_audio_data, on_audio_state);
	while (1) {
		audio_set_recording(current_mode == MODE_RECORDING);
		k_sleep(K_MSEC(100));
	}
}

/* Repeated, so that it can be read whenever the console is opened */
static void print_status(void)
{
	printk("OmiGOTCHI: up %u s, display %d, touch %s, mode %d, social %u%% (level %d)\n",
	       k_uptime_get_32() / 1000, display_status, touch_is_ready() ? "ok" : "FAILED",
	       current_mode, social_battery_get_percent(), social_battery_get_level());
	fault_report();
}

int main(void)
{
	fault_init();
	(void)gpio_pin_configure_dt(&alive_led, GPIO_OUTPUT_INACTIVE);
	printk("=== OmiGOTCHI v1.0.0 (no-BT) ===\n");

	social_battery_init();

	k_thread_create(&display_thread_data, display_stack, K_THREAD_STACK_SIZEOF(display_stack),
		display_thread_entry, NULL, NULL, NULL, K_PRIO_PREEMPT(6), 0, K_NO_WAIT);
	k_thread_create(&audio_thread_data, audio_stack, K_THREAD_STACK_SIZEOF(audio_stack),
		audio_thread_entry, NULL, NULL, NULL, K_PRIO_PREEMPT(5), 0, K_NO_WAIT);

	for (unsigned int tick = 0;; tick++) {
		touch_event_t tap;

		while (touch_get_tap(&tap)) {
			current_mode = (current_mode == MODE_RECORDING) ? MODE_IDLE : MODE_RECORDING;
			printk("Touch: x=%d, y=%d -> mode %d\n", tap.x, tap.y, current_mode);
		}

		if (board_is_charging()) current_mode = MODE_CHARGING;
		else if (current_mode == MODE_CHARGING) current_mode = MODE_IDLE;
		social_battery_set_mode(current_mode == MODE_RECORDING,
		                        current_mode == MODE_CHARGING);
		update_social_battery();

		/* Blue LED: 1 Hz blink while the main loop runs */
		if (tick % 5 == 0) (void)gpio_pin_toggle_dt(&alive_led);
		if (tick % 50 == 0) print_status();

		k_sleep(K_MSEC(100));
	}
}
