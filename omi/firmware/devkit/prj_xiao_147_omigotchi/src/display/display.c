/*
 * OmiGOTCHI: framebuffer on top of the Zephyr display driver
 *
 * The JD9853A panel, its reset line and the backlight are described in
 * overlay/xiao_147_omigotchi.overlay and initialized by Zephyr before main().
 */

#include "display.h"

#include <errno.h>
#include <string.h>

#include <zephyr/drivers/display.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>

#define FLUSH_ROWS 16

static const struct device *const lcd = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

static uint8_t fb[DISPLAY_FRAME_SIZE];
static uint16_t flush_buf[FLUSH_ROWS * DISPLAY_WIDTH];
static bool fb_dirty;

static uint16_t grey5_to_rgb565(uint8_t level)
{
	uint16_t v = level & 0x1F;

	return (v << 11) | (v << 6) | ((v >> 4) << 5) | v;
}

int display_init(void)
{
	int ret;

	if (!device_is_ready(lcd)) {
		printk("JD9853A: driver initialization failed\n");
		return -ENODEV;
	}

	/* Replace the random power-on contents before turning the panel on */
	fb_clear();
	ret = display_flush();
	if (ret == 0) {
		ret = display_blanking_off(lcd);
	}
	if (ret == 0) {
		printk("JD9853A: display ready (%dx%d)\n", DISPLAY_WIDTH, DISPLAY_HEIGHT);
	}

	return ret;
}

int display_flush(void)
{
	if (!fb_dirty) {
		return 0;
	}

	for (int y = 0; y < DISPLAY_HEIGHT; y += FLUSH_ROWS) {
		const uint8_t *src = &fb[y * DISPLAY_BYTES_PER_LINE];
		const struct display_buffer_descriptor desc = {
			.buf_size = sizeof(flush_buf),
			.width = DISPLAY_WIDTH,
			.height = FLUSH_ROWS,
			.pitch = DISPLAY_WIDTH,
		};
		int ret;

		for (size_t i = 0; i < ARRAY_SIZE(flush_buf); i++) {
			flush_buf[i] = sys_cpu_to_be16(grey5_to_rgb565(src[i]));
		}

		ret = display_write(lcd, 0, y, &desc, flush_buf);
		if (ret) {
			printk("JD9853A: write at row %d failed (%d)\n", y, ret);
			return ret;
		}
	}
	BUILD_ASSERT(DISPLAY_HEIGHT % FLUSH_ROWS == 0);

	fb_dirty = false;
	return 0;
}

int display_draw_bitmap(const uint8_t *buf)
{
	if (!buf) {
		return -EINVAL;
	}

	memcpy(fb, buf, sizeof(fb));
	fb_dirty = true;
	return 0;
}

uint8_t *fb_get(void)
{
	return fb;
}

static void draw_dot(int cx, int cy, int radius, uint8_t level)
{
	for (int y = -radius; y <= radius; y++) {
		for (int x = -radius; x <= radius; x++) {
			if (x * x + y * y <= radius * radius) {
				fb[(cy + y) * DISPLAY_BYTES_PER_LINE + cx + x] = level;
			}
		}
	}
}

void display_draw_logo(int active_dot)
{
	for (int i = 0; i < 3; i++) {
		draw_dot(DISPLAY_WIDTH / 2 + (i - 1) * 48, DISPLAY_HEIGHT / 2, 14,
			 i == active_dot ? 0x1F : 0x08);
	}
	fb_dirty = true;
}

void fb_clear(void)
{
	memset(fb, 0, sizeof(fb));
	fb_dirty = true;
}
