/*
 * OmiGOTCHI — main application entry
 *
 * Three threads:
 *   display (K_PRIO_COOP 4): animated logo + social battery UI
 *   audio   (K_PRIO_COOP 5): PDM mic capture
 *   main    (K_PRIO_COOP 3): state transitions, touch, BLE
 *
 * Stack sizes chosen for 256 KB nRF52840 RAM budget:
 *   display: 4096 bytes (logo + flush)
 *   audio:   3072 bytes (PDM init + buffer management)
 *   main:    4096 bytes (state machine, touch polling)
 */

#include <zephyr/kernel.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/services/bas.h>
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
#define BLE_PRIO      K_PRIO_COOP(6)

/* State machine */
typedef enum {
    MODE_IDLE,
    MODE_RECORDING,
    MODE_CHARGING
} device_mode_t;

static device_mode_t current_mode = MODE_IDLE;

/* ----------------------------------------------------------------
 * Display thread — animated logo + social battery UI
 * ---------------------------------------------------------------- */

static void display_thread(void, void *p1, void *p2)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);

	printk("Display thread started\n");

	int ret = display_init();
	if (ret) {
		printk("Display init failed: %d\n", ret);
		while (1) k_sleep(K_SECONDS(1));
	}

	int dot_state = 0;

	while (1) {
		/* Clear and draw logo */
		display_clear();
		display_draw_logo(dot_state);

		/* Flush framebuffer to display */
		display_flush();

		/* Slow pulse: 1 second per state change */
		k_sleep(K_MSEC(333));

		dot_state = (dot_state + 1) % 3;
	}
}

/* ----------------------------------------------------------------
 * Audio thread — PDM mic capture
 * ---------------------------------------------------------------- */

static void audio_thread(void *p1, void *p2)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);

	printk("Audio thread started\n");

	int ret = audio_init(on_audio_data, on_audio_state);
	if (ret) {
		printk("Audio init failed: %d\n", ret);
		while (1) k_sleep(K_SECONDS(1));
	}

	/* Start recording */
	audio_start();

	while (1) {
		k_sleep(K_MSEC(100));

		/* Stop when not in recording mode */
		if (current_mode != MODE_RECORDING) {
			audio_stop();
		}
	}
}

/* ----------------------------------------------------------------
 * Main thread — state machine, touch, BLE
 * ---------------------------------------------------------------- */

static void main_thread(void *p1, void *p2)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);

	printk("=== OmiGOTCHI starting ===\n");

	social_battery_init();

	while (1) {
		/* Check for touch events */
		touch_event_t touch;
		if (touch_poll(&touch) == 0 && touch.touched) {
			printk("Touch: x=%d, y=%d\n", touch.x, touch.y);

			if (current_mode == MODE_RECORDING) {
				current_mode = MODE_IDLE;
				printk("Recording stopped (touch)\n");
			} else {
				current_mode = MODE_RECORDING;
				printk("Recording started (touch)\n");
			}
		}

		/* Check charging status */
		if (is_charging()) {
			current_mode = MODE_CHARGING;
		} else if (current_mode == MODE_CHARGING) {
			current_mode = MODE_IDLE;
		}

		/* Update social battery */
		update_social_battery();

		k_sleep(K_MSEC(100));
	}
}

/* ----------------------------------------------------------------
 * Bluetooth callbacks
 * ---------------------------------------------------------------- */

static void bt_connected(struct bt_conn *conn, uint8_t conn_error)
{
	if (conn_error) {
		printk("Connection error: %d\n", conn_error);
		return;
	}

	printk("Bluetooth: connected\n");
}

static void bt_disconnected(struct bt_conn *conn, uint8_t reason)
{
	printk("Bluetooth: disconnected (reason=%d)\n", reason);
	bt_le_adv_start(BT_LE_ADV_CONN, NULL, 0, NULL, 0);
}

static const struct bt_conn_cb conn_callbacks = {
	.connected = bt_connected,
	.disconnected = bt_disconnected,
};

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

	ret = bt_bas_init(NULL);
	if (ret) return ret;

	ret = bt_dis_init();
	if (ret) return ret;

	ret = omi_protocol_init();
	if (ret) return ret;

	ret = bt_le_adv_start(BT_LE_ADV_CONN, NULL, 0, NULL, 0);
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

void main(void)
{
	printk("OmiGOTCHI v1.0.0\n");

	/* Initialize Bluetooth (runs before threads) */
	bt_init();

	/* Create threads */
	k_thread_create(&display_thread_data, display_stack_area,
			DISPLAY_STACK_SIZE,
			display_thread, NULL, NULL, NULL,
			DISPLAY_PRIO, K_NO_WAIT, K_FOREVER);

	k_thread_create(&audio_thread_data, audio_stack_area,
			AUDIO_STACK_SIZE,
			audio_thread, NULL, NULL, NULL,
			AUDIO_PRIO, K_NO_WAIT, K_FOREVER);

	k_thread_create(&main_thread_data, main_stack_area,
			MAIN_STACK_SIZE,
			main_thread, NULL, NULL, NULL,
			MAIN_PRIO, K_NO_WAIT, K_FOREVER);

	printk("All threads started\n");
}
