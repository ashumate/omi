#include "social_battery.h"
#include "omi_protocol.h"
#include <zephyr/kernel.h>

// Social battery state
static uint8_t social_level = 100;  // 0-100%
static social_level_t level = SOCIAL_FULL;

// Social battery drain rate (per second)
// Recording drains faster than idle
#define DRAIN_RATE_RECORDING  2  // 2% per second when recording
#define DRAIN_RATE_IDLE       0  // No drain when idle
#define CHARGE_RATE           1  // 1% per second when idle, not charging

// Activity tracking
static bool is_recording = false;
static bool is_charging = false;

void social_battery_init(void)
{
    social_level = 100;
    level = SOCIAL_FULL;
    printk("Social battery initialized: 100%%\n");
}

void update_social_battery(void)
{
    // Determine drain rate based on activity
    uint8_t drain = 0;
    
    if (is_charging) {
        // Charging: slowly recover
        if (social_level < 100) {
            social_level += CHARGE_RATE;
            if (social_level > 100) social_level = 100;
        }
    } else if (is_recording) {
        drain = DRAIN_RATE_RECORDING;
    } else {
        drain = DRAIN_RATE_IDLE;
    }
    
    // Apply drain
    if (drain > 0 && social_level >= drain) {
        social_level -= drain;
    } else if (drain > 0) {
        social_level = 0;
    }
    
    // Update level enum
    if (social_level <= 10) {
        level = SOCIAL_DEAD;
    } else if (social_level <= 30) {
        level = SOCIAL_LOW;
    } else if (social_level <= 60) {
        level = SOCIAL_NORMAL;
    } else {
        level = SOCIAL_FULL;
    }
    
    // Update Omi protocol (BLE)
    omi_update_social_battery(social_level);
}

social_level_t social_battery_get_level(void)
{
    return level;
}

uint8_t social_battery_get_percent(void)
{
    return social_level;
}

void social_battery_charge(uint8_t amount)
{
    is_charging = true;
    social_level += amount;
    if (social_level > 100) social_level = 100;
    omi_update_social_battery(social_level);
}

void social_battery_drain(uint8_t amount)
{
    is_recording = true;
    social_level -= amount;
    if (social_level > 100) social_level = 100;  // clamp
    omi_update_social_battery(social_level);
}
