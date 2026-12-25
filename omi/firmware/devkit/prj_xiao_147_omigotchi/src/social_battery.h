#pragma once

#include <zephyr/kernel.h>
#include <stdint.h>

/* Social battery levels */
typedef enum {
	SOCIAL_DEAD,    /* 0-10%  — dead, needs charging */
	SOCIAL_LOW,     /* 11-30% — low, warn user */
	SOCIAL_NORMAL,  /* 31-60% — average */
	SOCIAL_FULL,    /* 61-100% — fully charged */
} social_level_t;

/* Initialize the social battery tracker */
void social_battery_init(void);

/* Set current activity mode — call when mode changes */
void social_battery_set_mode(bool recording, bool charging);

/* Update social battery level (call periodically, e.g. every 100ms) */
void update_social_battery(void);

/* Get current social battery level enum */
social_level_t social_battery_get_level(void);

/* Get current percentage (0-100) */
uint8_t social_battery_get_percent(void);
