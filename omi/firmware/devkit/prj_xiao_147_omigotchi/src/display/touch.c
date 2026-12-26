/*
 * OmiGOTCHI: touch events from the Zephyr AXS5106L input driver
 */

#include "display.h"

#include <zephyr/input/input.h>

static const struct device *const touch_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_touch));

K_MSGQ_DEFINE(tap_queue, sizeof(touch_event_t), 4, 4);

static void touch_input_cb(struct input_event *evt, void *user_data)
{
	static touch_event_t pos;
	static bool pressed;

	ARG_UNUSED(user_data);

	switch (evt->code) {
	case INPUT_ABS_X:
		pos.x = evt->value;
		break;
	case INPUT_ABS_Y:
		pos.y = evt->value;
		break;
	case INPUT_BTN_TOUCH:
		/* The driver repeats this while the finger is down */
		if (evt->value && !pressed) {
			(void)k_msgq_put(&tap_queue, &pos, K_NO_WAIT);
		}
		pressed = evt->value;
		break;
	default:
		break;
	}
}
INPUT_CALLBACK_DEFINE(DEVICE_DT_GET(DT_CHOSEN(zephyr_touch)), touch_input_cb, NULL);

bool touch_is_ready(void)
{
	return device_is_ready(touch_dev);
}

bool touch_get_tap(touch_event_t *event)
{
	return k_msgq_get(&tap_queue, event, K_NO_WAIT) == 0;
}
