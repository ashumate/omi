/*
 * OmiGOTCHI — AXS5106L capacitive touch driver (I2C 0x63)
 *
 * Reads 14-byte reports from register 0x01.
 * Two touch points, 12-bit X/Y coordinates (big-endian).
 */

#include "display.h"

#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/gpio.h>

/* AXS5106L registers */
#define AXS5106L_REG_TOUCH_DATA  0x01
#define AXS5106L_I2C_ADDR        0x63
#define AXS5106L_REPORT_LEN      14

/* Touch I2C — try standard board labels */
#ifdef TOUCH_I2C_1_NODE
#define TOUCH_I2C_SPEC	I2C_DT_SPEC_GET(TOUCH_I2C_1_NODE)
#elif defined(DT_NODELABEL(i2c1))
#define TOUCH_I2C_SPEC	I2C_DT_SPEC_GET(DT_NODELABEL(i2c1))
#elif defined(DT_NODELABEL(i2c_1))
#define TOUCH_I2C_SPEC	I2C_DT_SPEC_GET(DT_NODELABEL(i2c_1))
#else
#error "No I2C node found for touch controller"
#endif

static const struct i2c_dt_spec i2c_touch = TOUCH_I2C_SPEC;
static const struct device *touch_int_gpio;

/* Parse 12-bit coordinate from AXS5106L format:
 * [X_high nibble | Y_high nibble] [X_lo] [Y_lo]
 */
static inline uint16_t parse_coord(const uint8_t *p)
{
	return (uint16_t)((p[0] >> 4) | ((uint16_t)p[1] << 4));
}

int touch_init(void)
{
	if (!i2c_dt_spec_is_ready(&i2c_touch)) {
		printk("AXS5106L: I2C not ready\n");
		return -ENODEV;
	}

	touch_int_gpio = device_get_binding("D7");
	if (!touch_int_gpio) {
		printk("AXS5106L: INT (D7) GPIO not found\n");
		return -ENODEV;
	}

	printk("AXS5106L touch driver ready (I2C 0x%02x, INT D7)\n",
	       AXS5106L_I2C_ADDR);
	return 0;
}

int touch_poll(touch_event_t *event)
{
	if (!event)
		return -EINVAL;

	/* Read 14-byte report from register 0x01 */
	uint8_t report[AXS5106L_REPORT_LEN];
	uint8_t reg = AXS5106L_REG_TOUCH_DATA;

	/* Write reg address, then read report */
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

	/* Touch count: low 4 bits of byte 1 */
	uint8_t count = report[1] & 0x0F;
	if (count == 0) {
		event->touched = false;
		return 0;
	}

	event->touched = true;

	/* Parse first touch point (6 bytes from offset 2) */
	uint8_t *p = &report[2];
	event->x = (int16_t)parse_coord(p);
	event->y = (int16_t)parse_coord(&p[2]);

	return 0;
}
