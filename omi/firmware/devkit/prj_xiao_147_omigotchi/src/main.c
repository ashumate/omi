/*
 * OmiGOTCHI — main application entry
 *
 * Three threads:
 *   display (K_PRIO_COOP 4): animated logo + social battery UI
 *   audio   (K_PRIO_COOP 5): PDM mic capture
 *   main    (K_PRIO_COOP 3): state transitions, touch, BLE, charging
 */

#include <zephyr/kernel.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/services/dis.h>
#include <zephyr/sys/printk.h>
#include <string.h>

#include "display/display.h"
#include "audio.h"
#include "omi_protocol.h"
#include "social_battery.h"

/* Stack sizes */
#define DISPLAY_STACK_SIZE 4096
#define AUDIO_STACK_SIZE   3072
#define MAIN_STACK_SIZE    4096

/* Thread control blocks */
static K_THREAD_STACK_DEFINE(display_stack_area, DISPLAY_STACK_SIZE);
static K_THREAD_STACK_DEFINE(audio_stack_area,   AUDIO_STACK_SIZE);
static K_THREAD_STACK_DEFINE(main_stack_area,    MAIN_STACK_SIZE);
static struct k_thread display_thread_data;
static struct k_thread audio_thread_data;
static struct k_thread main_thread_data;

/* Task priorities */
#define MAIN_PRIO     K_PRIO_COOP(3)
#define DISPLAY_PRIO  K_PRIO_COOP(4)
#define AUDIO_PRIO    K_PRIO_COOP(5)

/* State machine */
typedef enum {
	MODE_IDLE,
	MODE_RECORDING,
	MODE_CHARGING
} device_mode_t;

static device_mode_t current_mode = MODE_IDLE;
static bool prev_charging = false;

/* Audio callbacks */
static void on_audio_data(const uint8_t *opus_frame, size_t len);
static void on_audio_state(audio_state_t state);

/* Forward declarations */
extern bool board_is_charging(void);
extern int board_read_battery_mv(uint16_t *mv);

/* ----------------------------------------------------------------
 * Display thread
 * ---------------------------------------------------------------- */

static void display_thread_entry(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	printk("Display thread started\n");

	int ret = display_init();
	if (ret) {
		printk("Display init failed: %d\n", ret);
		while (1) k_sleep(K_SECONDS(1));
	}

	int dot_state = 0;
	while (1) {
		display_clear();
		display_draw_logo(dot_state);
		display_flush();
		k_sleep(K_MSEC(333));
		dot_state = (dot_state + 1) % 3;
	}
}

/* ----------------------------------------------------------------
 * Audio thread
 * ---------------------------------------------------------------- */

static void audio_thread_entry(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	printk("Audio thread started\n");

	int ret = audio_init(on_audio_data, on_audio_state);
	if (ret) {
		printk("Audio init failed: %d\n", ret);
		while (1) k_sleep(K_SECONDS(1));
	}

	audio_start();
	while (1) {
		k_sleep(K_MSEC(100));
		if (current_mode != MODE_RECORDING) {
			audio_stop();
		}
	}
}

/* ----------------------------------------------------------------
 * Audio callback implementations
 * ---------------------------------------------------------------- */

static void on_audio_data(const uint8_t *opus_frame, size_t len)
{
	ARG_UNUSED(opus_frame);
	ARG_UNUSED(len);
}

static void on_audio_state(audio_state_t state)
{
	ARG_UNUSED(state);
}

/* ----------------------------------------------------------------
 * Main thread
 * ---------------------------------------------------------------- */

static void main_thread_entry(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	printk("=== OmiGOTCHI starting ===\n");

	social_battery_init();
	social_battery_set_mode(false, false); /* Start idle, not charging */

	while (1) {
		bool touching = false;

		touch_event_t touch;
		if (touch_poll(&touch) == 0 && touch.touched) {
			touching = true;
			printk("Touch: x=%d, y=%d\n", touch.x, touch.y);
			if (current_mode == MODE_RECORDING) {
				current_mode = MODE_IDLE;
				printk("Recording stopped\n");
			} else {
				current_mode = MODE_RECORDING;
				printk("Recording started\n");
			}
		}

		/* Check charging state */
		bool charging = board_is_charging();
		if (charging && current_mode != MODE_CHARGING) {
			current_mode = MODE_CHARGING;
			printk("Charging detected\n");
		} else if (!charging && current_mode == MODE_CHARGING) {
			current_mode = MODE_IDLE;
			printk("Charging stopped\n");
		}

		/* Wire social battery mode */
		social_battery_set_mode(
			current_mode == MODE_RECORDING,
			current_mode == MODE_CHARGING
		);

		update_social_battery();

		k_sleep(K_MSEC(100));
	}
}

/* ----------------------------------------------------------------
 * Bluetooth init
 * ---------------------------------------------------------------- */

static int bt_init(void)
{
	int ret;

	ret = bt_enable(NULL);
	if (ret) {
		printk("BLE init failed (err %d)\n", ret);
		return ret;
	}

	ret = omi_protocol_init();
	if (ret) return ret;

	static const struct bt_le_adv_param adv_param = {
		.options = BT_LE_ADV_OPT_CONN,
	};

	ret = bt_le_adv_start(&adv_param, NULL, 0, NULL, 0);
	if (ret) {
		printk("Adv start failed (err %d)\n", ret);
		return ret;
	}

	printk("Bluetooth: ready\n");
	return 0;
}

/* ----------------------------------------------------------------
 * Main entry point
 * ---------------------------------------------------------------- */

int main(void)
{
	printk("OmiGOTCHI v1.0.0\n");

	bt_init();

	k_thread_create(&display_thread_data, display_stack_area,
			DISPLAY_STACK_SIZE,
			(k_thread_entry_t)display_thread_entry, NULL, NULL, NULL,
			DISPLAY_PRIO, 0, K_FOREVER);
	k_thread_start(&display_thread_data);

	k_thread_create(&audio_thread_data, audio_stack_area,
			AUDIO_STACK_SIZE,
			(k_thread_entry_t)audio_thread_entry, NULL, NULL, NULL,
			AUDIO_PRIO, 0, K_FOREVER);
	k_thread_start(&audio_thread_data);

	k_thread_create(&main_thread_data, main_stack_area,
			MAIN_STACK_SIZE,
			(k_thread_entry_t)main_thread_entry, NULL, NULL, NULL,
			MAIN_PRIO, 0, K_FOREVER);
	k_thread_start(&main_thread_data);

	printk("All threads started\n");
	return 0;
}
