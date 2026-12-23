#include <zephyr/kernel.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/services/bas.h>
#include <zephyr/bluetooth/services/dis.h>
#include <zephyr/sys/printk.h>
#include <string.h>

#include "display/display.h"
#include "audio.h"
#include "omi_protocol.h"
#include "social_battery.h"

// Task priorities
#define MAIN_PRIO     K_PRIO_COOP(3)
#define DISPLAY_PRIO  K_PRIO_COOP(4)
#define AUDIO_PRIO    K_PRIO_COOP(5)
#define BLE_PRIO      K_PRIO_COOP(6)

// State machine
typedef enum {
    MODE_IDLE,
    MODE_RECORDING,
    MODE_CHARGING
} device_mode_t;

static device_mode_t current_mode = MODE_IDLE;

// Display thread: renders logo with pulsing dots
void display_thread(void)
{
    printk("Display thread started\n");
    
    // Initialize display
    int ret = display_init();
    if (ret) {
        printk("Display init failed: %d\n", ret);
        while (1) k_sleep(K_SECONDS(1));
    }
    
    int dot_state = 0;
    
    while (1) {
        // Draw OMI logo with pulsing dots
        display_draw_logo(dot_state);
        
        // Slow pulse: 1 second per state change
        k_sleep(K_MSEC(333));
        
        dot_state = (dot_state + 1) % 3;
    }
}

// Audio thread: handles mic capture and BLE streaming
void audio_thread(void)
{
    printk("Audio thread started\n");
    
    int ret = audio_init(on_audio_data, on_audio_state);
    if (ret) {
        printk("Audio init failed: %d\n", ret);
        while (1) k_sleep(K_SECONDS(1));
    }
    
    // Start recording
    audio_start();
    
    while (1) {
        k_sleep(K_MSEC(100));
        
        // Check if we should stop recording
        if (current_mode != MODE_RECORDING) {
            audio_stop();
        }
    }
}

// Main thread: handles state transitions
void main_thread(void)
{
    printk("=== OmiGOTCHI starting ===\n");
    
    // Initialize touch
    touch_event_t touch;
    touch_init();
    
    // Main loop
    while (1) {
        // Check for touch events
        if (touch_poll(&touch) == 0 && touch.touched) {
            printk("Touch: x=%d, y=%d\n", touch.x, touch.y);
            
            // If recording, stop recording on touch
            if (current_mode == MODE_RECORDING) {
                current_mode = MODE_IDLE;
                printk("Recording stopped (touch)\n");
            } else {
                // Start recording
                current_mode = MODE_RECORDING;
                printk("Recording started (touch)\n");
            }
        }
        
        // Check charging status
        if (is_charging()) {
            current_mode = MODE_CHARGING;
            display_clear();
            // Show charging indicator
        } else if (current_mode == MODE_CHARGING) {
            current_mode = MODE_IDLE;
        }
        
        // Update social battery
        update_social_battery();
        
        k_sleep(K_MSEC(100));
    }
}

// Bluetooth callback when connection established
static void bt_connected(struct bt_conn *conn, uint8_t conn_error)
{
    if (conn_error) {
        printk("Connection error: %d\n", conn_error);
        return;
    }
    
    printk("Bluetooth: connected\n");
    // Notify Omi app that device is ready
}

// Bluetooth callback when disconnected
static void bt_disconnected(struct bt_conn *conn, uint8_t reason)
{
    printk("Bluetooth: disconnected (reason=%d)\n", reason);
    // Resume advertising
    bt_le_adv_start(BT_LE_ADV_CONN, NULL, 0, NULL, 0);
}

// Bluetooth connection info
BT_CONN_CB_DEFINE(conn_callbacks) = {
    .connected = bt_connected,
    .disconnected = bt_disconnected,
};

// Initialize Bluetooth
int bt_init(void)
{
    int ret;
    
    // Initialize BLE
    ret = bt_enable(NULL);
    if (ret) {
        printk("BLE init failed (err %d)\n", ret);
        return ret;
    }
    
    // Initialize BAS (Battery) and DIS (Device Information)
    ret = bt_bas_init(NULL);
    if (ret) return ret;
    
    ret = bt_dis_init();
    if (ret) return ret;
    
    // Initialize Omi GATT service (custom UUID)
    ret = omi_protocol_init();
    if (ret) return ret;
    
    // Start advertising
    ret = bt_le_adv_start(BT_LE_ADV_CONN, NULL, 0, NULL, 0);
    if (ret) {
        printk("Adv start failed (err %d)\n", ret);
        return ret;
    }
    
    printk("Bluetooth: ready\n");
    return 0;
}

// Main entry point
void main(void)
{
    printk("OmiGOTCHI v1.0.0\n");
    
    // Initialize display
    display_init();
    display_draw_logo(0);
    
    // Initialize audio
    audio_init(on_audio_data, on_audio_state);
    
    // Initialize Bluetooth
    bt_init();
    
    // Create threads
    k_thread_create(&display_tid, display_stack, DISPLAY_PRIO,
                    display_thread, NULL, NULL, NULL,
                    K_NO_WAIT, K_FOREVER);
    
    k_thread_create(&audio_tid, audio_stack, AUDIO_PRIO,
                    audio_thread, NULL, NULL, NULL,
                    K_NO_WAIT, K_FOREVER);
    
    k_thread_create(&main_tid, main_stack, MAIN_PRIO,
                    main_thread, NULL, NULL, NULL,
                    K_NO_WAIT, K_FOREVER);
    
    printk("All threads started\n");
}
