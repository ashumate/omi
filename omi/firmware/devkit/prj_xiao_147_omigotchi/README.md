# OmiGotchi Firmware — XIAO 1.47" IPS Display

**Status:** Phase 3 built, core recording works. Remaining tests pending.
**Board:** Seeed Studio XIAO 1.47" IPS Display (nRF52840 Plus)
**Framework:** Zephyr RTOS 4.5+ (NCS main)
**Branch:** `omigotchi-mvp` (local commit `29820dc1`, firmware v1.1.0)
**License:** MIT

## What Works on Hardware

| Feature | State | Notes |
|---|---|---|
| Boot + display + touch | ✅ | JD9853A raw SPI, AXS5106L I2C, USB console |
| Microphone to SD card | ✅ | 60s files, 0 bytes lost, verified by listening |
| 440 Hz test tone to SD | ✅ | Peak ±8000, verified by listening |
| SD write speed | ✅ | 378 KB/s, slowest write 19 ms (recording needs ~32 KB/s) |
| File numbering after restart | ✅ | Continues from highest number |
| USR1 button: start/stop/tone | ✅ | Tap-to-record, 60s limit |
| Bluetooth + notifications | ✅ | Via separate test image (LightBlue verified) |
| Bluetooth in main firmware | ⚠️ | Starts without error, no connection reported yet |
| Status screen | ⚠️ | Runs without errors, needs visual review |
| Battery voltage + charging | 🔲 | Written, no battery connected yet |
| Omi app integration | 🔲 | Not tried |

## Hardware Pin Map

| Component | Zephyr Node | Signal | Pin |
|---|---|---|---|
| LCD (JD9853A) | `&spi3` | SPI3 on CS/GND/DC (D2/D3) | P1.11 CS, P1.10 DC, P0.28 Reset |
| AXS5106L Touch | `&i2c1` | I2C1 at 0x63 | D11 (SCL), D12 (SDA) |
| PDM Microphone | `&pdm0` | CLK+DATA | P0.02 (CLK), P0.03 (DATA) |
| SD Card | `&spi3` | SPI3 on CS | P1.11 (CS — share with LCD) |
| USR1 (BTN_A) | — | User button 1 | P1.07 |
| USR2 (BTN_B) | — | User button 2 | P0.10 (shared with NFC) |
| Alive LED | `led2` | GPIO output | P0.20 |
| Battery | ADC0 | 10-bit, 0.6V ref | ADC channel 0 |

> ⚠️ **Pin note:** The brief's original pin numbers did not match the actual board. Mic clock is P0.02 (not P0.03), data is P0.03 (not P0.04). SD CS is P1.11 (not P0.06). USR1 is P1.07 (not P1.15).

## Build

```bash
# NCS main toolchain (for xiao_nrf52840_plus board support)
nrfutil sdk-manager toolchain launch --shell

# Build — no --shield flag (shield is newer than SDK)
cd omi/firmware/devkit/prj_xiao_147_omigotchi
west build

# Flash — copy UF2 to the board's USB mass storage
# Output: build/zephyr/zephyr.uf2
```

## Architecture

```
src/
├── main.c              ← Threads: display, audio, main
├── audio.c             ← DMIC capture, ring buffer (1s / 32 KB)
├── board.c             ← Battery ADC, charging GPIO
├── fault.c             ← Fault handling (card error, etc.)
├── social_battery.c    ← Social battery logic (Phase 4)
├── display/
│   ├── display.c/h     ← JD9853A init, 5bpp fb, chunked SPI flush
│   └── touch.c         ← AXS5106L I2C (unused in Phase 3)
└── panel_reset.c       ← LCD reset helper
```

## Design Decisions

1. **Zephyr drivers** — Uses Zephyr's built-in PDM/DMIC, SD, display, touch, and battery drivers (not hand-written). The brief's `zephyr/drivers/pdm.h` API is not used; Zephyr's DMIC API is used instead.
2. **1-second ring buffer (32 KB)** — 8 KB covers only 0.25s of card delay. 1 second of safety margin prevents data loss.
3. **60-second .omd files** — Each file is exactly 60 seconds: 16kHz × 2 bytes × 1ch × 60s = 1,920,000 bytes (not 720 KB). Data written continuously, saved every 5 seconds.
4. **GATT UUIDs: `19B10000`** — Omi app's service UUID. No need for `DeviceType.omigotchi`.
5. **Battery Service:** Standard `0x180F` (percent), not custom `19B20004` (mV).
6. **BLE test image** separate from main firmware — GATT tested in isolation first.

## Phase History

| Phase | Status | Description |
|-------|--------|-------------|
| Phase 0 | ✅ Done | Display + touch drivers, build system, social battery stub |
| Phase 1 | ✅ Done | BLE stack, GATT service skeleton, advertising |
| Phase 2 | ✅ Done | Recording to SD card (mic + tone), tap-to-record, 60s files |
| Phase 3 | 🔄 In Progress | Remaining tests: battery, charging, power loss, full card, Omi app |
| Phase 4 | 📋 Planned | Opus encoding, live streaming, Omi storage protocol, time sync, deletion policy |
| Phase 5 | 📋 Planned | Display sleep, conversation save, USB drive mode, social battery UI |

## Next Steps (Remaining Phase 3 Tests)

1. **Battery connected:** voltage steady, `charging` visible on USB
2. **Power cut while recording:** at most ~5s lost, audio still converts
3. **Card removed then reinserted:** clear message, then recovery
4. **Card nearly full:** warning, existing files untouched
5. **Main firmware over Bluetooth:** connect, watch status during recording, confirm no audio lost
6. **On battery (no computer):** recording still works
7. **Status screen:** visual review of each state

## Phase 4: Omi App Integration

**No Omi app changes needed for Phase 3.** Use existing Omi protocol.

**Phase 4 requirements:**
1. **Opus audio** — App accepts codec 1 (8kHz PCM), 20/21 (Opus). Our codec 0 would play back wrongly.
2. **Live streaming** on `19B10001` with Omi's 3-byte packet header.
3. **Device Information Service** — FW rev ≥3.0.20 (for current storage protocol). Model name: `OmiGotchi DevKit`.
4. **Time sync service** (`19B10030`) — board has no clock surviving power-off.
5. **Storage service** (`30295780`) — Omi's record format, confirmation commands, ring ID.
6. **Button service** (`23BA7924`) — double press for "save conversation."

**Storage design:** Speak Omi's protocol over BLE, store in numbered FAT files (not raw sectors). Fixed records per file, sequence number maps to file+position, old files deleted whole, saved stretches kept.

## Risks to Plan For

- **Overnight charging:** XIAO charges at 50 or 100 mA. At 50 mA, 1000 mAh takes 20+ hours. At 100 mA, ~10-12 hours.
- **Battery life unmeasured:** 1000 mAh lasts ~40 hours only if avg draw is ~20 mA (a guess).
- **BLE sync speed unmeasured:** 1 hour of Opus ≈ 14 MB. ~5 min at 50 KB/s, or 24 min at 10 KB/s.
- **Display sleep by motion alone** may keep screen on all day. Also turn off ~30s after last press/touch.
- **Console on battery** wakes chip ~1000 times/sec. Wastes power — easy to fix.
- **Privacy:** always-on recording of others may require consent. Visible indicator needed.

## References

- [OMI Core Architecture & Spec](OMI_CORE_ARCHITECTURE.md)
- [Phase 3 Implementation Brief](PHASE3_CLAUDE_BRIEF.md)
- [Phase 3 Test Plan](PHASE3_TEST_PLAN.md)
- [XIAO 1.47" Display Wiki](https://wiki.seeedstudio.com/getting_started_1.47_inch_touch_display_nrf52840/)
- [NCS Setup Guide](references/ncs-setup-guide.md)
