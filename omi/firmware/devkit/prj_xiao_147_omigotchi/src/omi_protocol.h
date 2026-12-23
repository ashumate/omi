#pragma once

#include <zephyr/kernel.h>
#include <stdint.h>

// Omi GATT service UUID (128-bit)
#define OMI_SERVICE_UUID  {0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0, \
                           0x93, 0xF3, 0xA3, 0xB5, 0x01, 0x00, 0x40, 0x6E}

// Characteristics
enum {
    OMI_CHAR_AUDIO    = 0x01,  // Audio data (notify)
    OMI_CHAR_STATUS   = 0x02,  // Device status (read/notify)
    OMI_CHAR_COMMAND  = 0x03,  // Commands from app (write)
    OMI_CHAR_SOCIAL   = 0x04,  // Social battery level (read/notify)
};

// Initialize the Omi GATT service
int omi_protocol_init(void);

// Send audio data to connected device
int omi_send_audio(const uint8_t *data, size_t len);

// Update device status
int omi_update_status(uint8_t status);

// Update social battery (0-100)
int omi_update_social_battery(uint8_t level);

// Get current mode (1=recording, 0=idle)
uint8_t omi_get_mode(void);
