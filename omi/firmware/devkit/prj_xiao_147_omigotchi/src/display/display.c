/*
 * OmiGOTCHI — JD9853A display driver (XIAO 1.47" IPS)
 *
 * Direct SPI communication with the JD9853A controller.
 * We manage the framebuffer ourselves and push RGB565 pixel
 * data over SPI using direct GPIO pin control.
 *
 * Display: 172x320 pixels, RGB565 mode (16-bit/pixel)
 * SPI:     D8=SCK, D10=MOSI, D2=CS, D3=DC
 * Framebuf: 5bpp palette, 1 byte per pixel (55040 bytes)
 */

#include "display.h"

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/kernel.h>
#include <string.h>

/* ----------------------------------------------------------------
 * Framebuffer — 5bpp, 1 byte per pixel
 * 172 cols x 320 rows = 55040 bytes
 * ---------------------------------------------------------------- */
static uint8_t fb[DISPLAY_FRAME_SIZE];
static bool fb_dirty = true;

/* Temporary buffer for SPI: 2 bytes per pixel = 110080 bytes */
static uint8_t spi_fb[DISPLAY_FRAME_SIZE * 2];

/* GPIO port device and SPI device */
static const struct device *gpio_port;
static const struct device *spi_port;

/* GPIO pin numbers — Seeed XIAO 1.47" board mapping */
#define PIN_CS   32  /* D2 = P1.00 */
#define PIN_DC   33  /* D3 = P1.01 */

/* SPI configuration */
static const struct spi_config spi_cfg = {
	.frequency = 40000000,
	.operation = SPI_OP_MODE_CONTROLLER | SPI_MODE_CPOL | SPI_MODE_CPHA
		   | SPI_WORD_SET(8),
	.slave = 0,
};

/* ----------------------------------------------------------------
 * 5bpp palette helpers
 * ---------------------------------------------------------------- */

static uint16_t bpp5_to_rgb565(uint8_t idx)
{
	uint8_t g = idx >> 2;
	uint8_t b = (idx << 2) & 0x3C;

	g = (g << 3) | (g >> 2);
	b = (b << 2) | (b >> 3);

	uint8_t r = (idx >> 3) & 0x07;
	r = (r << 3) | (r >> 2);

	return (uint16_t)((r << 11) | (g << 5) | b);
}

/* Set a single 5bpp pixel in the framebuffer */
static void fb_set_pixel(uint8_t *buf, int x, int y, uint8_t value)
{
	if (x < 0 || x >= DISPLAY_WIDTH || y < 0 || y >= DISPLAY_HEIGHT)
		return;
	buf[y * DISPLAY_BYTES_PER_LINE + x] = value;
}

/* ----------------------------------------------------------------
 * GPIO helpers
 * ---------------------------------------------------------------- */

static int gpio_cs_set(int val)
{
	return gpio_pin_set(gpio_port, PIN_CS, val);
}

static int gpio_dc_set(int val)
{
	return gpio_pin_set(gpio_port, PIN_DC, val);
}

static int gpio_init(void)
{
	gpio_port = device_get_binding("GPIO_1");
	if (!gpio_port) {
		printk("JD9853A: GPIO_1 not found\n");
		return -ENODEV;
	}

	spi_port = device_get_binding("SPI_1");
	if (!spi_port) {
		printk("JD9853A: SPI_1 not found\n");
		return -ENODEV;
	}

	int ret = gpio_pin_configure(gpio_port, PIN_CS, GPIO_OUTPUT_HIGH);
	if (ret) {
		printk("JD9853A: CS configure failed (%d)\n", ret);
		return ret;
	}

	ret = gpio_pin_configure(gpio_port, PIN_DC, GPIO_OUTPUT_LOW);
	if (ret) {
		printk("JD9853A: DC configure failed (%d)\n", ret);
		return ret;
	}

	return 0;
}

/* ----------------------------------------------------------------
 * SPI write helpers for JD9853A (Zephyr 4.x API)
 * ---------------------------------------------------------------- */

static int jd9853a_send_cmd(const uint8_t *data, size_t len)
{
	struct spi_buf buf = { .buf = (void *)data, .len = len };
	struct spi_buf_set buf_set = { .buffers = &buf, .count = 1 };

	gpio_cs_set(0);
	gpio_dc_set(0);
	int ret = spi_transceive(spi_port, &spi_cfg, &buf_set, NULL);
	gpio_cs_set(1);
	return ret;
}

static int jd9853a_send_data(const uint8_t *data, size_t len)
{
	if (!data || len == 0)
		return 0;

	struct spi_buf buf = { .buf = (void *)data, .len = len };
	struct spi_buf_set buf_set = { .buffers = &buf, .count = 1 };

	gpio_cs_set(0);
	gpio_dc_set(1);
	int ret = spi_transceive(spi_port, &spi_cfg, &buf_set, NULL);
	gpio_cs_set(1);
	return ret;
}

static int jd9853a_cmd(uint8_t cmd)
{
	return jd9853a_send_cmd(&cmd, 1);
}

static int jd9853a_cmd_data(uint8_t cmd, const uint8_t *data, size_t len)
{
	int ret = jd9853a_send_cmd(&cmd, 1);
	if (ret == 0 && data && len > 0) {
		ret = jd9853a_send_data(data, len);
	}
	return ret;
}

/* ----------------------------------------------------------------
 * JD9853A panel initialization sequence
 * ---------------------------------------------------------------- */

int jd9853a_panel_init(void)
{
	/* 1. Software reset */
	jd9853a_cmd(0x01);
	k_sleep(K_MSEC(150));

	/* 2. Exit sleep mode */
	jd9853a_cmd(0x11);
	k_sleep(K_MSEC(150));

	/* 3. Pixel format — RGB565 */
	uint8_t colmod_arg = 0x55;
	jd9853a_cmd_data(0x3A, &colmod_arg, 1);
	k_sleep(K_MSEC(20));

	/* 4. Memory access control */
	uint8_t madctl_arg = 0x00;
	jd9853a_cmd_data(0x36, &madctl_arg, 1);

	/* 5. Column address set: 0 → 171 */
	uint8_t caset[4] = { 0x00, 0x00, 0x00, 0xAB };
	jd9853a_cmd_data(0x2A, caset, 4);

	/* 6. Row address set: 0 → 319 */
	uint8_t raset[4] = { 0x00, 0x00, 0x01, 0x3F };
	jd9853a_cmd_data(0x2B, raset, 4);

	/* 7. Enter memory-write mode */
	jd9853a_cmd(0x2C);

	/* 8. Display on */
	jd9853a_cmd(0x29);
	k_sleep(K_MSEC(20));

	return 0;
}

/* ----------------------------------------------------------------
 * Display flush
 * ---------------------------------------------------------------- */

int display_flush(void)
{
	if (!fb_dirty)
		return 0;

	/* Convert 5bpp -> RGB565 */
	for (int i = 0; i < DISPLAY_FRAME_SIZE; i++) {
		uint16_t rgb565 = bpp5_to_rgb565(fb[i]);
		spi_fb[i * 2]     = (uint8_t)(rgb565 >> 8);
		spi_fb[i * 2 + 1] = (uint8_t)(rgb565 & 0xFF);
	}

	/* Send to display */
	struct spi_buf buf = { .buf = spi_fb, .len = sizeof(spi_fb) };
	struct spi_buf_set buf_set = { .buffers = &buf, .count = 1 };

	gpio_cs_set(0);
	gpio_dc_set(1);
	int ret = spi_transceive(spi_port, &spi_cfg, &buf_set, NULL);
	gpio_cs_set(1);

	fb_dirty = false;
	return ret;
}

/* ----------------------------------------------------------------
 * Public API
 * ---------------------------------------------------------------- */

int display_init(void)
{
	int ret;

	ret = gpio_init();
	if (ret)
		return ret;

	ret = touch_init();
	if (ret)
		printk("JD9853A: touch init failed (%d), continuing\n", ret);

	ret = jd9853a_panel_init();
	if (ret)
		return ret;

	memset(fb, 0, sizeof(fb));

	printk("JD9853A: display ready (%dx%d, 5bpp)\n",
	       DISPLAY_WIDTH, DISPLAY_HEIGHT);
	return 0;
}

int display_draw_bitmap(const uint8_t *buf)
{
	if (!buf)
		return -EINVAL;

	memcpy(fb, buf, sizeof(fb));
	fb_dirty = true;
	return 0;
}

uint8_t *display_get_framebuffer(void)
{
	return fb;
}

int display_draw_logo(int dot_state)
{
	memset(fb, 0, DISPLAY_FRAME_SIZE);

	static const int dot_x[] = {65, 78, 94, 107};
	static const int dot_y[] = {110, 110, 210, 210};

	uint8_t dot_colors[3] = {0x00, 0x10, 0x1F};

	for (int i = 0; i < 4; i++) {
		fb_set_pixel(fb, dot_x[i], dot_y[i], dot_colors[dot_state]);
	}

	fb_dirty = true;
	return 0;
}

int display_clear(void)
{
	memset(fb, 0, DISPLAY_FRAME_SIZE);
	fb_dirty = true;
	return 0;
}
