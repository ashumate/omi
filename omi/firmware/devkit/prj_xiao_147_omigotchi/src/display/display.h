#pragma once

#include <zephyr/kernel.h>
#include <zephyr/device.h>

/* 1.47" display: 172x320 pixels, 5 bits per pixel (1 byte/pixel storage) */
#define DISPLAY_WIDTH   172
#define DISPLAY_HEIGHT  320
#define DISPLAY_BPP     5   /* 5 bits per pixel palette (0-31) */
#define DISPLAY_BYTES_PER_LINE  DISPLAY_WIDTH  /* 1 byte per pixel */
#define DISPLAY_FRAME_SIZE (DISPLAY_BYTES_PER_LINE * DISPLAY_HEIGHT)  /* 55040 bytes */

/* LCD SPI pins (per board spec) */
#define LCD_SPI_DEV     "SPI_1"
#define LCD_CS_PIN      2    /* D2 = LCD-CS */
#define LCD_DC_PIN      3    /* D3 = LCD-DC */

/* ---- Display API ---- */
int display_init(void);

/* Initialize the JD9853A panel driver (raw SPI init sequence) */
int jd9853a_panel_init(void);

/* Flush framebuffer to display — converts 5bpp->RGB565, pushes over SPI */
int display_flush(void);

/* Draw a pre-built 5bpp bitmap to the full screen */
int display_draw_bitmap(const uint8_t *buf);

/* Get framebuffer pointer for direct pixel manipulation */
uint8_t *display_get_framebuffer(void);

/* Draw OMI logo with animated dots.
 * state=0 = dots off, state=1 = dots mid, state=2 = dots bright */
int display_draw_logo(int dot_state);

/* Clear the display */
int display_clear(void);

/* ---- Touch API (AXS5106L) ---- */
typedef struct {
	bool touched;
	int16_t x;
	int16_t y;
} touch_event_t;

int touch_init(void);
int touch_poll(touch_event_t *event);
