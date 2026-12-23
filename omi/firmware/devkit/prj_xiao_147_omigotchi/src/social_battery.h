#pragma once

#include <zephyr/kernel.h>
#include <stdint.h>

// Social battery levels
typedef enum {
    SOCIAL_DEAD = 0,    // 0-10%
    SOCIAL_LOW = 1,     // 11-30%
    SOCIAL_NORMAL = 2,  // 31-60%
    SOCIAL_FULL = 3,    // 61-100%
} social_level_t;

// Initialize social battery system
void social_battery_init(void);

// Update social battery based on activity
// Call periodically from main loop
void update_social_battery(void);

// Get current social level
social_level_t social_battery_get_level(void);

// Get percentage value
uint8_t social_battery_get_percent(void);

// Charge social battery (when idle)
void social_battery_charge(uint8_t amount);

// Drain social battery (when recording, interacting)
void social_battery_drain(uint8_t amount);
