# OmiGotchi Firmware — XIAO 1.47" IPS Display

**Status:** Phase 3 — OMI Core (BLE GATT + SD Audio Buffer + Status UI)
**Board:** Seeed Studio XIAO 1.47" IPS Display (nRF52840 Plus)
**Framework:** Zephyr RTOS (NCS main / Zephyr 4.5+)
**License:** MIT

## Overview

This firmware implements the **Omigotchi** — a personality-driven Omi device with a 1.47" color touch display. Phase 3 focuses on the core OMI functionality: BLE audio chunk transfer, local SD card audio storage, and a diagnostic status display.

- **BLE GATT service** — Real characteristics for audio chunks, session control, status, and battery
- **SD card audio buffer** — Offline recording with FATFS session management
- **Status display** — On-screen indicators for BLE, battery, memory, recording, and SD
- **Battery monitoring** — Real ADC voltage read with thresholds

## Hardware

| Component | Board Pin | Function |
|---|---|---|
| nRF52840 Plus | — | Main MCU |
| 1.47" IPS LCD | D2/D3 (SPI3) | JD9853A display driver |
| AXS5106L Touch | I2C1 (D11/D12, 0x63) | Present but unused in Phase 3 |
| PDM Mic | D0/D1 | Present but not yet implemented |
| SD Card | SPI3 D6 (P0.06 CS) | Audio storage (FATFS) |
| Battery | ADC channel 0 | Real voltage monitoring |
| Charging | GPIO pin | Charging indicator |

## Build

```bash
# NCS main toolchain (for xiao_nrf52840_plus board support)
nrfutil sdk-manager toolchain launch --shell

# Build Omigotchi
cd omi/firmware/devkit/prj_xiao_147_omigotchi
west build -b xiao_nrf52840_plus --shield seeed_xiao_display_1_47 -DCONF_FILE=prj_omigotchi.conf

# Flash
west flash
```

## Architecture

```
src/
├── main.c              ← State machine: session, recording, BLE, status
├── audio.c/h           ← Ring buffer + SD write integration
├── display/            ← LCD + touch drivers
│   ├── display.c/h     ← Framebuffer, status bar drawing
│   └── touch.c         ← AXS5106L driver (unused in Phase 3)
├── omi_protocol.c/h    ← Full GATT service (audio chunk, status, battery)
├── sd_manager.c/h      ← NEW: SD card init, session mgmt, chunk writing
├── display_status.c/h  ← NEW: Status bar, icons, progress bars
└── board.c             ← Battery ADC, charging detection
```

## Phase History

| Phase | Status | Description |
|-------|--------|-------------|
| Phase 1 | ✅ Done | Display driver (JD9853A), touch driver (AXS5106L), build system |
| Phase 2 | ✅ Done | BLE GATT skeleton verified (BLE works with current toolchain) |
| Phase 3 | 🔄 In Progress | OMI Core: BLE GATT + SD storage + Status UI (this phase) |
| Phase 4 | 📋 Planned | Personality/social battery, Opus encoding, PDM capture |
| Phase 5 | 📋 Planned | Touch interaction, animated sprites, OTA, encryption |

## Key Design Decisions (Phase 3)

1. **Chunked SPI flush** — Reduced display RAM from 165KB to 66KB (55KB fb + 11KB SPI)
2. **Ring buffer audio** — 8KB RAM ring buffer, flush to SD periodically
3. **Simple status UI** — Text + icons + progress bars, no bitmap sprites
4. **Offline-first** — Audio survives BLE disconnect via SD card storage
5. **K_PRIO_APP threads** — Cooperative, deterministic priority ordering

## Next Steps (Phase 3)

1. Implement `sd_manager.c` — SD init, FATFS mount, session management
2. Implement full `omi_protocol.c` — Real GATT characteristics
3. Implement `display_status.c` — Status bar, icons, memory/battery bars
4. Wire ring buffer audio → SD card
5. Implement battery ADC reading
6. Full integration test

## References

- [OMI Core Architecture & Spec](OMI_CORE_ARCHITECTURE.md) — Full Phase 3 spec
- [XIAO 1.47" Display Wiki](https://wiki.seeedstudio.com/getting_started_1.47_inch_touch_display_nrf52840/)
- [NCS Setup Guide](references/ncs-setup-guide.md)
