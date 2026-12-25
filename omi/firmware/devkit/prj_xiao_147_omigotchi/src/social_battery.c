/*
 * OmiGOTCHI — Social battery logic
 *
 * Tracks a gamified "social battery" that drains when recording
 * and charges when idle/charging. 4 levels: DEAD, LOW, NORMAL, FULL.
 */

#include "social_battery.h"
#include "omi_protocol.h"
#include <zephyr/kernel.h>

/* Spinlock for thread-safe mode updates */
static k_spinlock_t social_battery_lock;

/* Social battery state */
static uint8_t social_level = 100;  /* 0-100% */
static social_level_t level = SOCIAL_FULL;

/* Activity tracking — updated via set_mode() */
static bool is_recording = false;
static bool is_charging = false;

/* Drain/charge rates (per update cycle ~100ms) */
#define DRAIN_RATE_RECORDING  2  /* 2% per cycle = ~20%/sec when recording */
#define DRAIN_RATE_IDLE       0  /* No drain when idle */
#define CHARGE_RATE           1  /* 1% per cycle = ~10%/sec when charging */

void social_battery_init(void)
{
	social_level = 100;
	level = SOCIAL_FULL;
	is_recording = false;
	is_charging = false;
	printk("Social battery initialized: 100%%\n");
}

/* Set the current activity mode — called from main.c on mode change */
void social_battery_set_mode(bool recording, bool charging)
{
	k_spinlock_key_t key = k_spin_lock(&social_battery_lock);
	is_recording = recording;
	is_charging = charging;
	k_spin_unlock(&social_battery_lock, key);
}

void update_social_battery(void)
{
	/* Determine drain rate based on activity */
	uint8_t drain = 0;

	if (is_charging) {
		/* Charging: slowly recover */
		if (social_level < 100) {
			social_level += CHARGE_RATE;
			if (social_level > 100) {
				social_level = 100;
				is_charging = false;
			}
		}
	} else if (is_recording) {
		drain = DRAIN_RATE_RECORDING;
	} else {
		drain = DRAIN_RATE_IDLE;
	}

	/* Apply drain */
	if (drain > 0 && social_level >= drain) {
		social_level -= drain;
	} else if (drain > 0) {
		social_level = 0;
	}

	/* Update level enum */
	if (social_level <= 10) {
		level = SOCIAL_DEAD;
	} else if (social_level <= 30) {
		level = SOCIAL_LOW;
	} else if (social_level <= 60) {
		level = SOCIAL_NORMAL;
	} else {
		level = SOCIAL_FULL;
	}

	/* Update Omi protocol (BLE) */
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
