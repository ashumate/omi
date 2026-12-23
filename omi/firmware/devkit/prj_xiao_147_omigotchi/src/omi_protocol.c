#include "omi_protocol.h"
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/sys/byteorder.h>
#include <string.h>

#define OMI_SERVICE_UUID16 0xFFE0  // Use a standard UUID for now

static uint8_t current_status = 0;
static uint8_t current_social = 100;
static uint8_t current_mode = 0;

// Omi characteristic values (simplified for MVP)
// In production, these use dynamic GATT database
static uint8_t audio_val[1024];
static uint8_t status_val = 0;
static uint8_t command_val = 0;
static uint8_t social_val = 100;

// GATT service setup
static void setup_gatt_service(void)
{
    // TODO: Register GATT service with dynamic database
    // Service: Omi Custom Service (UUID 9ECADCA2-0EE5-A9E0-93F3-A3B50100406E)
    // Characteristics:
    //   Audio (Notify, 20 byte chunks)
    //   Status (Read/Notify, 1 byte)
    //   Command (Write, 1 byte)
    //   SocialBattery (Read/Notify, 1 byte)
    printk("TODO: Implement GATT service registration\n");
}

int omi_protocol_init(void)
{
    setup_gatt_service();
    return 0;
}

int omi_send_audio(const uint8_t *data, size_t len)
{
    // Send audio data via BLE notification
    // This would use bt_gatt_notify() in production
    if (!data || len > 20) return -EINVAL;
    memcpy(audio_val, data, len);
    // bt_gatt_notify(conn, audio_handle, audio_val, len);
    return 0;
}

int omi_update_status(uint8_t status)
{
    current_status = status;
    status_val = status;
    // Notify connected devices
    printk("Status: %d\n", status);
    return 0;
}

int omi_update_social_battery(uint8_t level)
{
    if (level > 100) level = 100;
    current_social = level;
    social_val = level;
    // Notify connected devices
    return 0;
}

uint8_t omi_get_mode(void)
{
    return current_mode;
}
