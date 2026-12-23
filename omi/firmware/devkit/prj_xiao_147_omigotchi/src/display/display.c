/*
 * OmiGOTCHI — JD9853A display driver (XIAO 1.47" IPS)
 *
 * Direct SPI communication with the JD9853A controller.
 * No Zephyr display driver — we manage the framebuffer
 * ourselves and push RGB565 pixel data over SPI.
 *
 * Display: 172x320 pixels, RGB565 mode (16-bit/pixel)
 * SPI:     D8=SCK, D10=MOSI, D2=CS, D3=DC (write-only)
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

/* ----------------------------------------------------------------
 * 5bpp palette helpers
 * Palette index 0-31 -> RGB565 color
 *   bits[4:3] = green high 2 bits
 *   bits[2:0] = blue high 3 bits
 * ---------------------------------------------------------------- */

static uint8_t rgb565_to_5bpp(uint16_t color)
{
	uint8_t g = (color >> 5) & 0x3F;
	uint8_t b = color & 0x1F;
	return (uint8_t)((g >> 4) | ((b >> 2) << 2));
}

static uint16_t bpp5_to_rgb565(uint8_t idx)
{
	uint8_t g = idx >> 2;       /* green high bits [4:3] */
	uint8_t b = (idx << 2) & 0x3C; /* blue high bits [4:2] */

	/* Replicate: 2-bit -> 5-bit, 3-bit -> 5-bit */
	g = (g << 3) | (g >> 2);
	b = (b << 2) | (b >> 3);

	/* Red = index high 3 bits, replicate to 5 */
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
 * SPI + GPIO setup for JD9853A
 * CS on D2 (from SPI_1 cs-gpios), DC on D3
 * ---------------------------------------------------------------- */

/* SPI devicetree spec — master, CPOL=1, CPHA=1, 8-bit, 40 MHz */
static const struct spi_dt_spec spi_dt = {
	.bus = SPI_DT_SPEC_GET(SPI_1),
	.config = {
		.operation = SPI_OP_MODE_MASTER | SPI_MODE_CPOL | SPI_MODE_CPHA,
		.word_size = 8,
		.max_speed = 40000000,
	},
};

/* GPIO descriptors — CS and DC from SPI_1 cs-gpios/dc-gpios */
static const struct gpio_dt_spec cs_spec =
	GPIO_DT_SPEC_GET(SPI_1, cs_gpios);
static const struct gpio_dt_spec dc_spec =
	GPIO_DT_SPEC_GET_OR(SPI_1, dc_gpios, {0});

/* Backlight on D18 — use device name (matches touch driver pattern) */
static const struct device *bl_dev;

static int display_backlight_enable(void)
{
	bl_dev = device_get_binding("D18");
	if (!bl_dev) {
		printk("JD9853A: backlight (D18) not found (fixed-on)\n");
		return 0;
	}
	int ret = gpio_pin_configure(bl_dev, 0, GPIO_OUTPUT_HIGH);
	if (ret)
		printk("JD9853A: backlight configure failed (%d)\n", ret);
	return ret;
}

/* ----------------------------------------------------------------
 * SPI write helpers for JD9853A
 * DC=0  => command byte
 * DC=1  => data byte(s)
 * ---------------------------------------------------------------- */

static void jd9853a_cmd(uint8_t cmd)
{
	gpio_pin_set_dt(&cs_spec, 0);
	gpio_pin_set_dt(&dc_spec, 0);
	spi_transceive(spi_dt.bus, &spi_dt.config, &cmd, 1, NULL, 0);
	gpio_pin_set_dt(&cs_spec, 1);
}

static void jd9853a_data(const uint8_t *data, size_t len)
{
	if (!data || len == 0)
		return;
	gpio_pin_set_dt(&cs_spec, 0);
	gpio_pin_set_dt(&dc_spec, 1);
	spi_transceive(spi_dt.bus, &spi_dt.config, data, len, NULL, 0);
	gpio_pin_set_dt(&cs_spec, 1);
}

static void jd9853a_cmd_data(uint8_t cmd, const uint8_t *data, size_t len)
{
	gpio_pin_set_dt(&cs_spec, 0);
	gpio_pin_set_dt(&dc_spec, 0);
	spi_transceive(spi_dt.bus, &spi_dt.config, &cmd, 1, NULL, 0);
	if (data && len > 0) {
		gpio_pin_set_dt(&dc_spec, 1);
		spi_transceive(spi_dt.bus, &spi_dt.config, data, len, NULL, 0);
	}
	gpio_pin_set_dt(&cs_spec, 1);
}

/* ----------------------------------------------------------------
 * JD9853A panel initialization sequence
 *
 * 1. SWRESET  (0x01) — software reset
 * 2. SLPOUT   (0x11) — exit sleep mode, wait 120ms
 * 3. COLMOD   (0x3A) — pixel format RGB565 (0x55)
 * 4. MADCTL   (0x36) — memory access control (portrait)
 * 5. CASET    (0x2A) — column address range (0–171)
 * 6. RASET    (0x2B) — row address range (0–319)
 * 7. MEMWR    (0x2C) — memory write mode (stays armed)
 * 8. DISPON   (0x29) — display on, wait 20ms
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

	/* 4. Memory access control: portrait, normal orientation */
	uint8_t madctl_arg = 0x00;
	jd9853a_cmd_data(0x36, &madctl_arg, 1);

	/* 5. Column address set: 0 → 171 (172 pixels) */
	uint8_t caset[4] = { 0x00, 0x00, 0x00, 0xAB };
	jd9853a_cmd_data(0x2A, caset, 4);

	/* 6. Row address set: 0 → 319 (320 pixels) */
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
 * Display flush — convert framebuffer to RGB565, push over SPI
 *
 * After jd9853a_panel_init(), the display is in MEMWR mode.
 * We convert each 5bpp pixel -> RGB565 and send the entire
 * framebuffer in a single SPI transaction.
 * ---------------------------------------------------------------- */

int display_flush(void)
{
	if (!fb_dirty)
		return 0;

	/* Convert 5bpp framebuffer -> RGB565 byte stream */
	for (int i = 0; i < DISPLAY_FRAME_SIZE; i++) {
		uint16_t rgb565 = bpp5_to_rgb565(fb[i]);
		spi_fb[i * 2]     = (uint8_t)(rgb565 >> 8);
		spi_fb[i * 2 + 1] = (uint8_t)(rgb565 & 0xFF);
	}

	/* Send to display (MEMWR is already armed) */
	gpio_pin_set_dt(&cs_spec, 0);
	gpio_pin_set_dt(&dc_spec, 1);
	spi_transceive(spi_dt.bus, &spi_dt.config,
		       spi_fb, sizeof(spi_fb), NULL, 0);
	gpio_pin_set_dt(&cs_spec, 1);

	fb_dirty = false;
	return 0;
}

/* ----------------------------------------------------------------
 * Public API
 * ---------------------------------------------------------------- */

int display_init(void)
{
	int ret;

	/* Initialize SPI controller */
	ret = spi_setup(spi_dt.bus);
	if (ret) {
		printk("JD9853A: SPI setup failed (%d)\n", ret);
		return ret;
	}

	/* Initialize CS GPIO */
	if (!gpio_is_ready_dt(&cs_spec)) {
		printk("JD9853A: CS (D2) not ready\n");
		return -ENODEV;
	}
	ret = gpio_pin_configure_dt(&cs_spec, GPIO_OUTPUT_HIGH);
	if (ret) {
		printk("JD9853A: CS configure failed (%d)\n", ret);
		return ret;
	}

	/* Initialize DC GPIO */
	if (!gpio_is_ready_dt(&dc_spec)) {
		printk("JD9853A: DC (D3) not ready\n");
		return -ENODEV;
	}
	ret = gpio_pin_configure_dt(&dc_spec, GPIO_OUTPUT_LOW);
	if (ret) {
		printk("JD9853A: DC configure failed (%d)\n", ret);
		return ret;
	}

	/* Backlight — enable (D18) */
	ret = display_backlight_enable();
	if (ret)
		printk("JD9853A: backlight init failed (%d)\n", ret);

	/* Initialize touch controller */
	ret = touch_init();
	if (ret)
		printk("JD9853A: touch init failed (%d), continuing without touch\n",
		       ret);

	/* Initialize the JD9853A panel */
	ret = jd9853a_panel_init();
	if (ret)
		return ret;

	/* Clear framebuffer */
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
	/* Clear framebuffer */
	memset(fb, 0, DISPLAY_FRAME_SIZE);

	/* Dot positions around center (86, 160) */
	static const int dot_x[] = {65, 78, 94, 107};
	static const int dot_y[] = {110, 110, 210, 210};

	/* Palette indices: off=0, mid=0x10, bright=0x1F */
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
