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
| GT911 Touch | D7 (I2C + INT) | Capacitive touch |
| PDM Mic | D0/D1 | Audio capture |
| SD Card | D6 (SPI) | Logo/assets storage |
| BTN_A | D19 | User button |
| BTN_B | D15 | User button |
| Battery | JST 2.0 | 3.7V LiPo |

## Build

```bash
# Setup Zephyr
export ZEPHYR_BASE=/path/to/zephyr
source $ZEPHYR_BASE/zephyr-env.sh

# Build Omigotchi
cd omi/firmware/devkit/prj_xiao_147_omigotchi
west build --board seeed_xiao_nrf52840_147_display

# Flash
west flash
```

## Architecture

```
src/
├── main.c            ← State machine, threads
├── audio.c/h         ← PDM mic capture
├── display/          ← LCD + touch drivers
│   ├── display.c/h   ← Framebuffer, bitmap drawing
│   ├── logo.c        ← OMI logo bitmap
│   └── touch.c       ← GT911 touch driver
├── omi_protocol.c/h  ← BLE GATT service
├── social_battery.c/h ← Personality logic
└── board.c           ← Board-specific init
```

## MVP Limitations

| Feature | MVP Status |
|---|---|
| Display | JD9853A init TODO (needs board-specific sequence) |
| Touch | GT911 driver skeleton (needs GPIO binding) |
| Audio | PDM capture skeleton (Opus integration in omicore) |
| Logo | Placeholder dots (SD card loading TODO) |
| BLE | GATT service skeleton (dynamic DB TODO) |
| Social Battery | Core logic complete |

## Next Steps

1. **JD9853A init sequence** — implement proper display init
2. **Seeed_GFX2 integration** — use their library for display/touch
3. **SD card loading** — load logo bitmap from SD
4. **Full BLE GATT** — dynamic database with Omi protocol
5. **Audio pipeline** — PDM → Opus encode → BLE stream

## References

- [XIAO 1.47" Display Wiki](https://wiki.seeedstudio.com/getting_started_1.47_inch_touch_display_nrf52840/)
- [Seeed GFX2 Library](https://github.com/Seeed-Studio/Seeed_GFX2)
- [Omi DevKit1 Firmware](https://docs.omi.me/doc/hardware/DevKit1)
