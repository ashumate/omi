#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>

/* 1.47" display: 172x320, one byte per pixel holding a 5-bit grey level */
#define DISPLAY_WIDTH   172
#define DISPLAY_HEIGHT  320
#define DISPLAY_BYTES_PER_LINE  DISPLAY_WIDTH
#define DISPLAY_FRAME_SIZE (DISPLAY_BYTES_PER_LINE * DISPLAY_HEIGHT)

/* ---- Display API ---- */
int display_init(void);

/* Send the framebuffer to the panel if it changed */
int display_flush(void);

/* Copy a full-screen bitmap to the framebuffer */
int display_draw_bitmap(const uint8_t *buf);

uint8_t *fb_get(void);

/* Draw three dots; the one selected by active_dot (0-2) is bright */
void display_draw_logo(int active_dot);

void fb_clear(void);

/* ---- Touch API ---- */
typedef struct {
	int16_t x;
	int16_t y;
} touch_event_t;

bool touch_is_ready(void);

/* Get the next tap, reported once per finger press. False if there is none. */
bool touch_get_tap(touch_event_t *event);
