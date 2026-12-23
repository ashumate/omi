#include "display.h"
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/sys/byteorder.h>

#define GT911_I2C_ADDR    0x5D
#define GT911_CMD_REG     0x8040
#define GT911_STATUS_REG  0x8141
#define GT911_DATA_REG    0x8142
#define GT911_FINGER_CNT  0x814E

static const struct device *i2c_dev;
static const struct device *touch_int_gpio;

int touch_init(void)
{
    // Get I2C device
    i2c_dev = device_get_binding(TOUCH_I2C_DEV);
    if (!i2c_dev) {
        printk("Error: I2C_1 not found\n");
        return -ENODEV;
    }
    
    // Get touch interrupt GPIO (D7)
    // TODO: Define GPIO port and pin for D7
    // For XIAO 1.47" display, D7 maps to P1_11
    // This needs board-specific GPIO definition
    
    printk("TODO: Complete touch_init with GPIO binding\n");
    return 0;
}

int touch_poll(touch_event_t *event)
{
    if (!i2c_dev || !event) return -EINVAL;
    
    // Read finger count
    uint8_t count;
    int ret = i2c_reg_read_byte(i2c_dev, GT911_I2C_ADDR, GT911_FINGER_CNT, &count);
    if (ret) {
        event->touched = false;
        return ret;
    }
    
    if (count == 0) {
        event->touched = false;
        return 0;
    }
    
    // Read first finger position
    uint8_t data[5];
    ret = i2c_read(i2c_dev, data, 5, GT911_DATA_REG);
    if (ret) {
        event->touched = false;
        return ret;
    }
    
    event->touched = true;
    // Parse X,Y from data (little-endian, 12-bit per axis)
    event->x = data[1] | ((data[2] & 0x0F) << 8);
    event->y = data[3] | ((data[4] & 0x0F) << 8);
    
    return 0;
}
