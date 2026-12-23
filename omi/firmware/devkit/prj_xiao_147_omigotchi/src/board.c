#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/sys/util.h>

// Board: XIAO 1.47" IPS Display (nRF52840 Plus)
// Pin mapping from board spec:
//   D0  = PDM_CLK
//   D1  = PDM_DATA
//   D2  = LCD_CS
//   D3  = LCD_DC
//   D6  = SD_CS
//   D7  = TOUCH_INT
//   D8  = SPI_SCK
//   D9  = SPI_MISO
//   D10 = SPI_MOSI
//   D15 = BTN_B
//   D19 = BTN_A
//   D18 = LCD_BL (backlight)

// Battery ADC channel
#define BATTERY_ADC_CHANNEL  0  // ADC_BAT pin

// Initialize board-specific hardware
int board_init(void)
{
    // Initialize battery monitoring
    const struct device *adc_dev = device_get_binding("ADC_0");
    if (!adc_dev) {
        printk("Warning: ADC not found\n");
    }
    
    // Enable LCD backlight (D18)
    // TODO: Configure backlight GPIO
    
    // Enable SD card (D6)
    // TODO: Configure SD card SPI CS
    
    printk("Board init: XIAO 1.47\" IPS Display\n");
    return 0;
}

// Read battery voltage (mV)
int board_read_battery_mv(uint16_t *mv)
{
    // TODO: Read ADC channel for battery voltage
    // Convert ADC reading to mV using board-specific scaling
    *mv = 0;
    return 0;
}

// Check if device is charging
bool board_is_charging(void)
{
    // Check charging LED or battery status register
    // The BQ25100 has a CHG_STATUS pin that indicates charging state
    return false;
}
