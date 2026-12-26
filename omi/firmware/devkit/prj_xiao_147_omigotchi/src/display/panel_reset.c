/*
 * Early JD9853A reset
 *
 * After a reset that hits the panel while it is awake, such as when the MCU
 * restarts without a power cycle, the JD9853 needs 120 ms before it accepts
 * Sleep Out (datasheet 10.3.6, note 7). The ST7789V driver only waits about
 * 20 ms, which left the screen blank. Reset the panel here and wait, so that it
 * is already asleep when the driver resets it again: 5 ms are enough then.
 */

#include <zephyr/device.h>
#include <zephyr/drivers/mipi_dbi.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>

#define PANEL_RESET_PRIORITY 82

/* Run after the MIPI DBI bus and before the display driver */
BUILD_ASSERT(CONFIG_MIPI_DBI_INIT_PRIORITY < PANEL_RESET_PRIORITY);
BUILD_ASSERT(PANEL_RESET_PRIORITY < CONFIG_DISPLAY_INIT_PRIORITY);

static int panel_reset(void)
{
	const struct device *bus = DEVICE_DT_GET(DT_PARENT(DT_CHOSEN(zephyr_display)));
	int ret;

	if (!device_is_ready(bus)) {
		return -ENODEV;
	}

	ret = mipi_dbi_reset(bus, 10);
	k_msleep(130);

	return ret;
}
SYS_INIT(panel_reset, POST_KERNEL, PANEL_RESET_PRIORITY);
