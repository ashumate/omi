#pragma once

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/input/input.h>

// 1.47" display: 172x320 pixels
#define DISPLAY_WIDTH   172
#define DISPLAY_HEIGHT  320
#define DISPLAY_BPP     5   // 5 bits per pixel (0-31)
#define DISPLAY_BYTES_PER_LINE ((DISPLAY_WIDTH * DISPLAY_BPP + 7) / 8)
#define DISPLAY_FRAME_SIZE (DISPLAY_BYTES_PER_LINE * DISPLAY_HEIGHT)

// JD9853A LCD SPI pins (per board spec)
#define LCD_SPI_DEV     "SPI_1"
#define LCD_CS_PIN      2    // D2 = LCD_CS
#define LCD_DC_PIN      3    // D3 = LCD_DC

// GT911 touch I2C pins
#define TOUCH_I2C_DEV   "I2C_1"
#define TOUCH_INT_PIN   7    // D7 = TOUCH_INT

// Initialize display hardware. Returns 0 on success.
int display_init(void);

// Initialize the JD9853A panel driver
int jd9853a_panel_init(void);

// Draw a 5bpp bitmap to the display
// buf is DISPLAY_BYTES_PER_LINE * DISPLAY_HEIGHT bytes
// The bitmap is drawn at (0,0) covering the full screen
int display_draw_bitmap(const uint8_t *buf);

// Get a pointer to the framebuffer for direct manipulation
uint8_t *display_get_framebuffer(void);

// Touch: get current touch state
typedef struct {
    bool touched;
    int16_t x;
    int16_t y;
} touch_event_t;

int touch_init(void);
int touch_poll(touch_event_t *event);

// Logo: draw OMI logo with animated dots
// state=0 = dots off, state=1 = dots mid, state=2 = dots bright
int display_draw_logo(int dot_state);

// Clear the display
int display_clear(void);
