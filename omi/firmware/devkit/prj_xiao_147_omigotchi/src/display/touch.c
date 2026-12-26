/*
 * OmiGOTCHI — AXS5106L capacitive touch driver (I2C 0x63)
 *
 * Reads 14-byte reports from register 0x01.
 * Two touch points, 12-bit X/Y coordinates (big-endian).
 * Uses I2C1 from the board devicetree.
 */

#include "display.h"

#include <zephyr/device.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/gpio.h>

/* AXS5106L registers */
#define AXS5106L_REG_TOUCH_DATA  0x01
#define AXS5106L_I2C_ADDR        0x63
#define AXS5106L_REPORT_LEN      14

/* I2C spec — I2C1 is labeled 'xiao_i2c' on the Seeed XIAO board */
static const struct i2c_dt_spec i2c_touch = {
	.bus = DEVICE_DT_GET(DT_NODELABEL(xiao_i2c)),
	.addr = (uint16_t)DT_REG_ADDR(DT_NODELABEL(xiao_i2c)),
};

/* Interrupt GPIO on D7 = P1.05 (GPIO 37) */
static const struct device *touch_int_gpio;

/* Parse 12-bit coordinate from AXS5106L format */
static inline uint16_t parse_coord(const uint8_t *p)
{
	return (uint16_t)((p[0] >> 4) | ((uint16_t)p[1] << 4));
}

int touch_init(void)
{
	if (!i2c_is_ready_dt(&i2c_touch)) {
		printk("AXS5106L: I2C not ready\n");
		return -ENODEV;
	}

	touch_int_gpio = device_get_binding("GPIO_1");
	if (!touch_int_gpio) {
		printk("AXS5106L: GPIO_1 not found\n");
		return -ENODEV;
	}

	int ret = gpio_pin_configure(touch_int_gpio, 5, GPIO_INPUT);
	if (ret) {
		printk("AXS5106L: INT pin configure failed (%d)\n", ret);
		return ret;
	}

	printk("AXS5106L touch driver ready (I2C 0x%02x, INT D7)\n",
	       AXS5106L_I2C_ADDR);
	return 0;
}

int touch_poll(touch_event_t *event)
{
	if (!event)
		return -EINVAL;

	uint8_t report[AXS5106L_REPORT_LEN];
	uint8_t reg = AXS5106L_REG_TOUCH_DATA;

	int ret = i2c_write_dt(&i2c_touch, &reg, 1);
	if (ret < 0) {
		event->touched = false;
		return ret;
	}

	ret = i2c_read_dt(&i2c_touch, report, sizeof(report));
	if (ret < 0) {
		event->touched = false;
		return ret;
	}

	uint8_t count = report[1] & 0x0F;
	if (count == 0) {
		event->touched = false;
		return 0;
	}

	event->touched = true;

	uint8_t *p = &report[2];
	event->x = (int16_t)parse_coord(p);
	event->y = (int16_t)parse_coord(&p[2]);

	return 0;
}
