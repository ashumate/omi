# OmiGOTCHI Firmware — XIAO 1.47" IPS Display

**Status:** MVP development
**Board:** Seeed Studio XIAO 1.47" IPS Display (nRF52840 Plus)
**Framework:** Zephyr RTOS
**License:** MIT

## Overview

This firmware implements the **Omigotchi** — a personality-driven Omi device with a 1.47" color touch display. The MVP features:

- **OMI logo** with pulsing dots (5bpp bitmap, ~3.5KB frame)
- **PDM microphone** audio capture
- **BLE connection** to Omi app
- **Touch input** to start/stop recording
- **Social battery** logic (drains while recording, charges while idle)

## Hardware

| Component | Board Pin | Function |
|---|---|---|
| nRF52840 Plus | — | Main MCU |
| 1.47" IPS LCD | D2/D3 (SPI) | JD9853A display driver |
| AXS5106L Touch | D7 (I2C + INT) | Capacitive touch (I2C 0x63) |
| PDM Mic | D0/D1 | Audio capture |
| SD Card | D6 (SPI) | Logo/assets storage |
| BTN_A | D19 | User button |
| BTN_B | D15 | User button |
| Battery | JST 2.0 | 3.7V LiPo |

## Build

```bash
export ZEPHYR_BASE=/root/ncs/zephyr
export PATH=/opt/zephyr-sdk-1.0.1/bin:$PATH
cd omi/firmware/devkit

# Boot test: LEDs and USB console only
cmake -S prj_xiao_147_omigotchi/boot_test -B build/boot_test -GNinja \
  -DCMAKE_PREFIX_PATH=$ZEPHYR_BASE/share/zephyr-package -DBOARD=xiao_nrf52840_plus
ninja -C build/boot_test

# OmiGOTCHI
cmake -B build/build_xiao_147_omigotchi -GNinja \
  -DCMAKE_PREFIX_PATH=$ZEPHYR_BASE/share/zephyr-package -DBOARD=xiao_nrf52840_plus \
  -DCONF_FILE=prj_xiao_147_omigotchi/prj_omigotchi.conf \
  -DDTC_OVERLAY_FILE=overlay/xiao_147_omigotchi.overlay
ninja -C build/build_xiao_147_omigotchi
```

Double-tap reset and copy `zephyr/zephyr.uf2` to the USB drive.

## Debugging

The console is a USB serial port provided by the firmware itself, so its name
differs from the bootloader's. A status line is printed every 5 seconds.

| XIAO LED | Meaning |
|---|---|
| Red, green, blue in turn | Boot test runs |
| Blue, 1 Hz | OmiGOTCHI main loop runs |
| Red, fast for 5 s | Fatal error, then restart; the console prints `PREVIOUS CRASH` |

Do not enable `CONFIG_LOG_MODE_IMMEDIATE`: it overflows the 512 byte stack of
the USB driver thread as soon as the bus is suspended.

## Architecture

```
src/
├── main.c            ← State machine, threads
├── audio.c/h         ← PDM mic capture
├── display/          ← LCD + touch drivers
│   ├── display.c/h   ← Framebuffer, bitmap drawing
│   ├── logo.c        ← OMI logo bitmap
│   └── touch.c       ← tap events from the AXS5106L input driver
├── omi_protocol.c/h  ← BLE GATT service
├── social_battery.c/h ← Personality logic
├── fault.c/h         ← Crash indicator and report
└── board.c           ← Board-specific init
```

## MVP Limitations

| Feature | MVP Status |
|---|---|
| Display | Zephyr ST7789V driver (JD9853A compatible); works on hardware |
| Touch | Zephyr AXS5106L driver; works on hardware |
| Audio | ⚠️ PDM capture skeleton (Opus integration in omicore) |
| Logo | Three animated placeholder dots |
| BLE | ❌ GATT service skeleton (dynamic DB registration needed) |
| Social Battery | ✅ Core logic complete |

## Next Steps

1. **Flash test** — verify display lights up with logo animation
2. **Touch test** — verify AXS5106L coordinates report correctly
3. **SD card init** — `app_sd_init()` + FATFS mount for offline storage
4. **Battery ADC** — implement `board_read_battery_mv()`
5. **Charging** — wire BQ25100 /CHG_STATUS pin
6. **GATT service** — dynamic registration with Omi app UUID
7. **Opus encoding** — integrate omicore codec for audio
8. **Personality sprites** — bitmap expressions per battery level

## References

- [XIAO 1.47" Display Wiki](https://wiki.seeedstudio.com/getting_started_1.47_inch_touch_display_nrf52840/)
- [Seeed GFX2 Library](https://github.com/Seeed-Studio/Seeed_GFX2)
- [Omi DevKit1 Firmware](https://docs.omi.me/doc/hardware/DevKit1)
