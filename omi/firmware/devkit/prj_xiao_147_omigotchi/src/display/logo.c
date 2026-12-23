#include "display.h"

// OMI logo bitmap (172x320, 5bpp)
// For MVP: simple placeholder
// The actual logo bitmap will be loaded from SD card in production

// Dot pulse animation: toggle between two frames
// Frame 0: dots dim, Frame 1: dots bright
static const uint8_t logo_frame_0[DISPLAY_FRAME_SIZE] = {
    // All zeros for MVP - dots will be drawn via set_pixel_5bpp
    [0 ... DISPLAY_FRAME_SIZE-1] = 0x00
};

static const uint8_t logo_frame_1[DISPLAY_FRAME_SIZE] = {
    // All zeros for MVP - dots drawn via set_pixel_5bpp
    [0 ... DISPLAY_FRAME_SIZE-1] = 0x00
};

// Load logo from SD card (production)
// For MVP, use the frame buffers above
int logo_load_from_sd(const char *path)
{
    // TODO: Load bitmap from SD card
    // SD card path: /logo.bmp
    // Parse BMP header, extract 5bpp bitmap data
    printk("TODO: logo_load_from_sd from SD card\n");
    return 0;
}

// Get current logo frame for animation
const uint8_t *logo_get_frame(int index)
{
    if (index < 0 || index > 1) return NULL;
    return (index == 0) ? logo_frame_0 : logo_frame_1;
}
