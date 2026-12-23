#include "display.h"
#include <zephyr/drivers/display.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/sys/byteorder.h>
#include <string.h>

// Framebuffer: 5bpp, padded to byte boundary
static uint8_t fb[DISPLAY_FRAME_SIZE];
static bool fb_dirty = true;

// JD9853A display controller commands
#define JD9853A_SWRESET   0x01
#define JD9853A_SLPOUT    0x11
#define JD9853A_DISPON    0x29
#define JD9853A_CASET     0x2A
#define JD9853A_RASET     0x2B
#define JD9853A_RAMWR     0x2C
#define JD9853A_COLMOD    0x3A

// Initialize the display hardware
int display_init(void)
{
    // Initialize the JD9853A panel driver
    int ret = jd9853a_panel_init();
    if (ret) return ret;
    
    // Initialize touch controller
    ret = touch_init();
    if (ret) {
        printk("Warning: touch init failed (%d), continuing without touch\n", ret);
    }
    
    // Clear framebuffer
    memset(fb, 0, sizeof(fb));
    return 0;
}

// JD9853A panel initialization sequence
int jd9853a_panel_init(void)
{
    // TODO: Implement JD9853A initialization
    // This sends initialization commands via SPI
    // 1. Software reset (0x01)
    // 2. Sleep out (0x11), wait 120ms
    // 3. Display on (0x29)
    // The exact sequence depends on the board schematic
    printk("JD9853A panel init: TODO - use board-specific sequence\n");
    return 0;
}

// Draw a 5bpp bitmap to the full screen
int display_draw_bitmap(const uint8_t *buf)
{
    if (!buf) return -EINVAL;
    
    // Copy to framebuffer
    memcpy(fb, buf, sizeof(fb));
    fb_dirty = true;
    
    // TODO: Push framebuffer to display via SPI
    // This would typically use the display API or direct SPI
    return 0;
}

// Get framebuffer pointer for direct manipulation
uint8_t *display_get_framebuffer(void)
{
    return fb;
}

// OMI logo bitmap (5bpp, 172x320)
// Dots state: 0=off, 1=mid, 2=bright (dot brightness changes)
// Layout: "OMI" text in center, dots above and below
// We'll use a simple approach: dot positions in the bitmap data

// Helper: set a single 5bpp pixel
static void set_pixel_5bpp(uint8_t *buf, int x, int y, uint8_t value)
{
    if (x < 0 || x >= DISPLAY_WIDTH || y < 0 || y >= DISPLAY_HEIGHT) return;
    
    int byte_idx = (y * DISPLAY_BYTES_PER_LINE) + (x / 8);
    int bit_idx = 7 - (x % 8);
    
    // Clear the bit, then set it to the new value
    // Since 5bpp, each byte holds 1 pixel (not 8)
    // Actually for 5bpp, we need to handle the bit packing properly
    // For simplicity, let's use 1 byte per pixel (wastes 3 bits)
    buf[byte_idx] = value;
}

// Draw OMI logo with pulsing dots
int display_draw_logo(int dot_state)
{
    memset(fb, 0x00, sizeof(fb));
    
    // OMI text: we'll draw this as a bitmap from SD card later
    // For now, leave space in the center (y=100 to y=220)
    
    // Dots: draw above and below the text
    // Dot positions (relative to center of screen)
    // Center: x=86, y=160 (middle of 320)
    
    uint8_t dot_colors[3] = {0x00, 0x10, 0x1F}; // off, mid, bright
    
    // Draw 4 dots around the center
    int dot_offset[] = {-15, -8, 8, 15};
    int num_dots = 4;
    
    for (int i = 0; i < num_dots; i++) {
        // Above text
        set_pixel_5bpp(fb, 86 + dot_offset[i], 120, dot_colors[dot_state]);
        // Below text
        set_pixel_5bpp(fb, 86 + dot_offset[i], 200, dot_colors[dot_state]);
    }
    
    fb_dirty = true;
    return 0;
}

// Clear the display
int display_clear(void)
{
    memset(fb, 0x00, sizeof(fb));
    fb_dirty = true;
    return 0;
}
