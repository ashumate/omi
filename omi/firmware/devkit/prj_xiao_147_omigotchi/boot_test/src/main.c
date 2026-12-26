/*
 * Boot test: cycles the red, green and blue LEDs of the XIAO module and prints
 * a heartbeat on the USB console. The LEDs do not depend on USB, so they tell
 * "the firmware does not run" apart from "USB does not work".
 */

#include "fault.h"

#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>

static const struct gpio_dt_spec leds[] = {
	GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios),
	GPIO_DT_SPEC_GET(DT_ALIAS(led1), gpios),
	GPIO_DT_SPEC_GET(DT_ALIAS(led2), gpios),
};

int main(void)
{
	fault_init();

	for (size_t i = 0; i < ARRAY_SIZE(leds); i++) {
		(void)gpio_pin_configure_dt(&leds[i], GPIO_OUTPUT_INACTIVE);
	}

	for (unsigned int n = 0;; n++) {
		const struct gpio_dt_spec *led = &leds[n % ARRAY_SIZE(leds)];

		(void)gpio_pin_set_dt(led, 1);
		k_msleep(500);
		(void)gpio_pin_set_dt(led, 0);

		printk("boot test: alive, uptime %u ms\n", k_uptime_get_32());
		fault_report();
	}
}
