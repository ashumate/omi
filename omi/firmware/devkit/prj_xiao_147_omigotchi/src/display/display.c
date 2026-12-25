/*
 * OmiGOTCHI — JD9853A display driver (XIAO 1.47" IPS)
 *
 * Direct SPI communication with the JD9853A controller.
 * We manage the framebuffer ourselves and push RGB565 pixel
 * data over SPI using devicetree-based GPIO + SPI APIs.
 *
 * Display: 172x320 pixels, RGB565 mode (16-bit/pixel)
 * SPI:     40 MHz, CPOL=1, CPHA=1 (mode 3)
 * Framebuf: 5bpp palette, 1 byte per pixel (55040 bytes)
 * Flush:   chunked — 32 lines at a time (~11KB per chunk)
 *
 * Memory: 55KB fb + 11KB flush_buf = 66KB total (down from 165KB)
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

/* Partial-line flush buffer: 32 rows * 172 cols * 2 bytes RGB565 = 11008 bytes */
#define FLUSH_ROW_CHUNK 32
#define FLUSH_BUF_SIZE (FLUSH_ROW_CHUNK * DISPLAY_WIDTH * 2)
static uint8_t flush_buf[FLUSH_BUF_SIZE];

/* GPIO CS pin — D2 = P1.00 = GPIO_1 pin 0 (per board spec) */
#define LCD_CS_PIN_NUM    0  /* P1.00 = D2 */

/* GPIO DC pin — D3 = P1.01 = GPIO_1 pin 1 */
#define LCD_DC_PIN_NUM    1  /* P1.01 = D3 */

/* SPI spec — SPI_1 on the XIAO 1.47" board */
static const struct device *spi_dev;
static struct spi_config spi_cfg;
static struct spi_dt_spec spi_dt;

/* GPIO port — GPIO_1 on nRF52840 (port 1) */
static const struct device *gpio_port;

/* ----------------------------------------------------------------
 * 5bpp palette helpers
 * ---------------------------------------------------------------- */

static uint16_t bpp5_to_rgb565(uint8_t idx)
{
	uint8_t r = (idx >> 3) & 0x07;
	r = (r << 3) | (r >> 2);

	uint8_t g = idx >> 2;
	g = (g << 3) | (g >> 2);

	uint8_t b = (idx << 2) & 0x3C;
	b = (b << 2) | (b >> 3);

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
 * GPIO helpers (port 1, using pin macros)
 * ---------------------------------------------------------------- */

static int gpio_cs_set(int val)
{
	return gpio_pin_set(gpio_port, LCD_CS_PIN_NUM, val);
}

static int gpio_dc_set(int val)
{
	return gpio_pin_set(gpio_port, LCD_DC_PIN_NUM, val);
}

/* ----------------------------------------------------------------
 * Chunked flush: convert and send 32 lines at a time
 * ---------------------------------------------------------------- */

static int display_flush_chunked(void)
{
	int num_chunks = (DISPLAY_HEIGHT + FLUSH_ROW_CHUNK - 1) / FLUSH_ROW_CHUNK;

	for (int chunk = 0; chunk < num_chunks; chunk++) {
		int row_start = chunk * FLUSH_ROW_CHUNK;
		int row_end = MIN(row_start + FLUSH_ROW_CHUNK, DISPLAY_HEIGHT);
		int rows = row_end - row_start;
		int len = rows * DISPLAY_WIDTH * 2;

		/* Convert 5bpp -> RGB565 for this chunk */
		for (int y = 0; y < rows; y++) {
			int src_row = row_start + y;
			for (int x = 0; x < DISPLAY_WIDTH; x++) {
				int idx = fb[src_row * DISPLAY_BYTES_PER_LINE + x];
				uint16_t rgb565 = bpp5_to_rgb565(idx);
				int pos = (y * DISPLAY_WIDTH + x) * 2;
				flush_buf[pos]     = (uint8_t)(rgb565 >> 8);
				flush_buf[pos + 1] = (uint8_t)(rgb565 & 0xFF);
			}
		}

		/* Send this chunk over SPI */
		struct spi_buf buf = { .buf = flush_buf, .len = len };
		struct spi_buf_set buf_set = { .buffers = &buf, .count = 1 };
		int ret = spi_transceive_dt(&spi_dt, &buf_set, NULL);
		if (ret) {
			printk("JD9853A: SPI flush chunk %d failed (%d)\n",
			       chunk, ret);
			return ret;
		}
	}

	return 0;
}

/* ----------------------------------------------------------------
 * SPI write helpers for JD9853A (Zephyr 4.x spi_dt_spec API)
 * ---------------------------------------------------------------- */

static int jd9853a_send_cmd(const uint8_t *data, size_t len)
{
	struct spi_buf buf = { .buf = (void *)data, .len = len };
	struct spi_buf_set buf_set = { .buffers = &buf, .count = 1 };

	gpio_cs_set(0);
	gpio_dc_set(0);
	int ret = spi_transceive_dt(&spi_dt, &buf_set, NULL);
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
	int ret = spi_transceive_dt(&spi_dt, &buf_set, NULL);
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

	/* 5. Column address set: 0 -> 171 */
	uint8_t caset[4] = { 0x00, 0x00, 0x00, 0xAB };
	jd9853a_cmd_data(0x2A, caset, 4);

	/* 6. Row address set: 0 -> 319 */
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
 * Display flush (chunked)
 * ---------------------------------------------------------------- */

int display_flush(void)
{
	if (!fb_dirty)
		return 0;

	/* CS low, DC high (data mode), send chunked */
	gpio_cs_set(0);
	gpio_dc_set(1);

	int ret = display_flush_chunked();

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

	/* Get GPIO_1 port (port 1 = P1.x pins) */
	gpio_port = device_get_binding("GPIO_1");
	if (!gpio_port) {
		printk("JD9853A: GPIO_1 not found\n");
		return -ENODEV;
	}
	/* Manually configure SPI spec (DTS lacks spi-max-frequency on SPI1) */
	spi_dev = device_get_binding("SPI_1");
	if (!spi_dev) {
		printk("JD9853A: SPI_1 not found\n");
		return -ENODEV;
	}
	spi_dt.bus = spi_dev;
	spi_dt.config = spi_cfg;
	spi_cfg.frequency = 40000000;
	spi_cfg.operation = SPI_OP_MODE_MASTER | SPI_MODE_CPOL | SPI_MODE_CPHA;
	
	spi_cfg.operation |= SPI_WORD_SET(8);

	ret = gpio_pin_configure(gpio_port, LCD_CS_PIN_NUM, GPIO_OUTPUT_HIGH);
	if (ret) {
		printk("JD9853A: CS configure failed (%d)\n", ret);
		return ret;
	}

	ret = gpio_pin_configure(gpio_port, LCD_DC_PIN_NUM, GPIO_OUTPUT_LOW);
	if (ret) {
		printk("JD9853A: DC configure failed (%d)\n", ret);
		return ret;
	}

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
