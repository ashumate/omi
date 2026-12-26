# OmiGotchi — Phase 3 Implementation Brief

**Target:** `omi/firmware/devkit/prj_xiao_147_omigotchi/`
**MCU:** nRF52840 Plus, 256KB RAM, 1MB Flash
**Display:** 1.47" IPS, 172×320, JD9853A driver (5bpp fb = 55KB)
**Mic:** Integrated PDM on XIAO 1.47" board (PDM0: CLK=D0/P0.03, DATA=D1/P0.04)
**Framework:** Zephyr RTOS, NCS main / Zephyr 4.5+ (board target added after v3.4.3)
**Build:** `west build -b xiao_nrf52840_plus --shield seeed_xiao_display_1_47 -DCONF_FILE=prj_omigotchi.conf`

---

## What Has Already Been Done (Phase 1 & 2)

### Phase 1 — Display & Touch Drivers ✅
- `src/display/display.c` — Full JD9853A raw SPI init, 5bpp fb (55KB), chunked flush (32 rows), SPI 40MHz
- `src/display/touch.c` — AXS5106L I2C driver (0x63), 14-byte report
- `src/display/display.h` — All display + touch API declarations

### Phase 2 — BLE Works ✅
- BLE stack initializes and advertises successfully (verified by prior agent)
- `src/omi_protocol.c` — GATT service is a **TODO stub** — `setup_gatt_service()` prints "TODO"
- `src/omi_protocol.h` — UUID definitions exist (`19B20000-...`)
- Config: `CONFIG_BT_GATT_DYNAMIC_DB=y` already set

### Phase 0 — Social Battery (deferred) ✅/📋
- `src/social_battery.c/h` — Core logic exists but disconnected from modes
- **This phase will REMOVE social_battery.c/h** (deferred to Phase 4)

### Other Components (stubs)
- `src/audio.c` — All operations are no-ops
- `src/board.c` — Battery read returns 0, charging check returns false
- `src/display/logo.c` — Blank 5bpp frames
- `src/main.c` — Has threading + state machine but calls undefined functions

---

## Phase 3 Goals — Make the Device Actually Work

1. **BLE GATT Service** — Real implementation with 4 GATT characteristics
2. **SD Card Audio Buffer** — FATFS session management, store audio chunks
3. **PDM Microphone** — Real hardware audio capture (16kHz, 16-bit PCM)
4. **Sine Wave Test Tone** — 440Hz tone in audio engine (bridge before PDM, then bypass)
5. **Status Display** — Simple on-screen indicators (BLE, battery, memory, recording)
6. **Battery Monitor** — Real ADC voltage read with thresholds

### Out of Scope (DEFERRED)
- ❌ Opus encoding (raw PCM 16-bit for now)
- ❌ Touch interaction (AXS5106L present but unused)
- ❌ Personality/social battery (Phase 4)
- ❌ Animated sprites / OTA
- ❌ Physical form factor (Phase 3f — sketch + print)

### Physical Form Factor Concepts (Phase 3f — after firmware works)
- **Concept A:** Small cube with keyring (~lipstick size, ~45×20×20mm)
- **Concept B:** Flat iPhone clip-on (~65×35×8mm, like Pocket AI)

---

## Architecture (Read OMI_CORE_ARCHITECTURE.md for full spec)

### Audio Pipeline
```
PDM Mic (16kHz, 16-bit) ───┐
                             ├──→ Audio Ring Buffer (8KB) ───→ SD Card (FATFS)
Sine Wave (440Hz) ──────────┘                                    │
                                                              Session folders
                                                              chunk_XXXXX.bin (PCM)
```

### BLE GATT Service (19B20000-...)
| Char | UUID | Props | Size | Description |
|------|------|-------|------|-------------|
| AudioChunk | 19B20001 | Notify | ≤20B | PCM frame data, seq-numbered |
| AudioMetadata | 19B20002 | Write | 8B | START/STOP/PURGE/QUERY |
| DeviceStatus | 19B20003 | Notify+Read | 1B | Bit flags |
| BatteryLevel | 19B20004 | Notify+Read | 2B | Voltage mV (LE) |

### DeviceStatus Flags
```
Bit 0: REC        Bit 4: SD_FULL
Bit 1: CHARGING   Bit 5: LOW_BATT
Bit 2: BLE_CONN   Bit 6: SYNCING
Bit 3: SD_OK      Bit 7: ERROR
```

### SD File Layout
```
/OMIGOTCHI/
  .omidata           — Session index (512 bytes, 76 entries)
  SESSION_0001/
    metadata.bin     — 40-byte header (magic+session_id+time+battery+chunks)
    chunk_00001.bin  — Audio data (raw 16-bit PCM, ~1-4KB each)
```

---

## Current File Inventory

```
omi/firmware/devkit/prj_xiao_147_omigotchi/
├── CMakeLists.txt          ← UPDATED: added sd_manager.c, display_status.c; removed social_battery.c, logo.c
├── prj_omigotchi.conf      ← Needs SD/FATFS additions, heap increase
├── xiao_147_omigotchi.overlay  ← Has I2C1 + PDM0, needs SD card SPI
├── README.md               ← UPDATED
├── OMI_CORE_ARCHITECTURE.md ← FULL SPEC (REFERENCE THIS)
├── OMI_CORE_DIAGRAM.html  ← Visual architecture
├── SOCIAL_BATTERY_SPEC.md ← Reference (social battery deferred)
└── src/
    ├── main.c              ← Threading + state machine (needs simplification)
    ├── audio.c             ← Stub (needs ring buffer + PDM driver)
    ├── audio.h             ← Needs ring buffer API
    ├── omi_protocol.c      ← TODO stub (needs full GATT)
    ├── omi_protocol.h      ← UUIDs + new flags/status API
    ├── board.c             ← Battery read stub (needs real ADC)
    ├── display/
    │   ├── display.c       ← JD9853A driver (WORKING — keep as-is)
    │   ├── display.h       ← API declarations (keep as-is)
    │   └── touch.c         ← AXS5106L driver (WORKING — keep as-is)
    ├── social_battery.c    ← EXISTS — DELETE
    ├── social_battery.h    ← EXISTS — DELETE
    └── display_status.c    ← NEW — status display module
    └── sd_manager.c        ← NEW — SD card manager
```

---

## Implementation Order (Follow This Sequence)

### Phase 3a — Configuration & SD Card (START HERE)
1. Update `prj_omigotchi.conf` — Add FATFS, disk access, increase heap to 8192
2. Update `xiao_147_omigotchi.overlay` — Add SD card SPI on D6 (verify CS pin)
3. Create `src/sd_manager.c` + `src/sd_manager.h` — SD init, FATFS mount, session creation
4. Build & verify SD card mounts at boot
5. Test: create file on SD, write/read bytes

### Phase 3b — BLE GATT + PDM Microphone (MAKE DEVICE RECORD)
6. Update `omi_protocol.h` — Add status flags enum, new API signatures
7. Implement `omi_protocol.c` — Real GATT service with 4 characteristics via `BT_GATT_PRIMARY_SERVICE()`
8. Audio chunk notification with sequence numbers
9. Command handler for AudioMetadata writes
10. Test with nRF Connect app
11. **Implement PDM driver** in `audio.c`:
    - Use `NRFX_PDM` peripheral (overlay already has `&pdm0 { status = "okay"; }`)
    - Double buffer: A (3200B) / B (3200B) for 16kHz mono, 16-bit
    - Callback: `pdm_callback()` copies samples to ring buffer
    - Config: 16000Hz, PDM_EDGE_CLK_ACTIVE_HIGH, PDM_WORD_LENGTH_16
12. **Implement sine wave test tone** (440Hz) in `audio.c`:
    - `generate_sine_wave()` produces 1600 samples/frame at 16kHz
    - During PDM testing, toggle between sine wave and real PDM
    - Verifies entire pipeline: start → generate → ring buffer → SD
13. Test: play chunk_00001.bin in Audacity → should hear 440Hz tone (or real mic)

### Phase 3c — Status Display
14. Create `src/display_status.c` + `src/display_status.h`
15. Status bar, battery bars, memory bar, SD bar, recording dot, BLE icon
16. All drawn with existing `fb_set_pixel()` — no bitmap sprites needed
17. Wire status flags from all subsystems

### Phase 3d — Battery Monitor
18. Update `board.c` — Real `board_read_battery_mv()` (10-bit, 0.6V ref, divisor 3.0)
19. Real `board_is_charging()` using GPIO
20. Wire to BLE BatteryLevel + display

### Phase 3e — Integration & Clean Up
21. Simplify `main.c` — remove social_battery refs, use new status flags
22. Delete: `social_battery.c`, `social_battery.h`, `logo.c`
23. Verify full build compiles
24. End-to-end test: START_SESSION → PDM capture → SD → BLE → display → STOP

### Phase 3f — Form Factor Design (deferred)
25. Sketch design options, 3D model, print prototype, order battery

---

## Memory Budget (Critical — Stay Within Limits)

```
FRAMEBUFFER (5bpp):       55,040 B  — FIXED
CHUNKED SPI BUFFER:       11,008 B  — reduced from 110KB (32 rows × 172 × 2 bytes)
BLE STACK (Zephyr BT):    ~20,000 B
FATFS BUFFERS:            12,288 B  — CONFIG_FATFS_DISK_CACHE_SIZE=12K
AUDIO RING BUFFER:         8,192 B  — 8KB static
PDM DOUBLE BUFFER:         6,400 B  — 2 × 1600 samples × 2 bytes
GATT TABLES:              ~1,500 B
APP HEAP:                 8,192 B   — CONFIG_HEAP_MEM_POOL_SIZE=8192
KERNEL/BSS/NONINIT:       ~30,000 B
──────────────────────────────────────
TOTAL:                    ~153,620 B  (59% of 256KB)
HEADROOM:                 ~108,524 B  (41%)
```

**Key PDM concern:** 16-bit PCM at 16kHz = 32 KB/s. Ring buffer (8KB) flush must happen at least every 250ms. Default flush interval: 1 second. Monitor for overflow in testing.

---

## PDM Driver Reference

The XIAO 1.47" board has PDM0 enabled in the overlay:
```dts
&pdm0 {
    status = "okay";
    pinctrl-0 = <&pdm0_default>;
    pinctrl-1 = <&pdm0_sleep>;
    pinctrl-names = "default", "sleep";
};
```

Key Zephyr PDM API (NRFX_PDM):
```c
#include <zephyr/drivers/pdm.h>

const struct device *pdm = device_get_binding("PDM_0");
struct pdm_config cfg = {
    .frequency = 16000,
    .edge = PDM_EDGE_CLK_ACTIVE_HIGH,
    .mode = PDM_MODE_STEREO,
    .word_length = PDM_WORD_LENGTH_16,
    .clkspersample = PDM_CLKSPERSAMPLE_80,
    .gain = {0, 0},
};
pdm_configure(pdm, &cfg);
pdm_buffer_setup(pdm, buf_a, size_a, buf_b, size_b);
pdm_callback_set(pdm, callback_fn);
pdm_start(pdm);
pdm_stop(pdm);
```

---

## Display Rendering Notes

- 172×320, 5bpp storage (1 byte per pixel)
- `display_get_framebuffer()` → `uint8_t*` to 55KB fb
- `display_flush()` converts to RGB565 in chunks, pushes over SPI
- Use existing `fb_set_pixel()` for all drawing (text, icons, bars)
- Battery bars: 4 vertical bars, 8×4 pixels, increasing fill
- Memory bar: horizontal, 40px wide, 4px tall, grayscale fill

---

## Key Files to Read First

1. `src/display/display.c` — Pixel drawing reference (fb_set_pixel, display_flush)
2. `src/display/display.h` — Display API
3. `OMI_CORE_ARCHITECTURE.md` — Full spec
4. `prj_omigotchi.conf` — Current config (add FATFS)
5. `xiao_147_omigotchi.overlay` — Device tree (add SD SPI)
6. `src/omi_protocol.c` — Stub (replace with real GATT)
7. `src/main.c` — Current threading model
8. `src/audio.c` — Current stub (add ring buffer + PDM)
9. `src/board.c` — Current stub (add real ADC)

---

## Build Verification

```bash
cd omi/firmware/devkit/prj_xiao_147_omigotchi
west build -b xiao_nrf52840_plus --shield seeed_xiao_display_1_47 -DCONF_FILE=prj_omigotchi.conf
```

If build fails:
- Check for missing includes or undefined symbols
- Verify all new files are in CMakeLists.txt
- Check config flags in prj_omigotchi.conf
- Verify overlay syntax with `west build -t dt`

---

## Notes for the Agent

- The display driver is **WORKING** and should NOT be modified beyond adding display_status.c
- The touch driver is **WORKING** but NOT USED in Phase 3 — keep touch.c untouched
- BLE **stack works** — only GATT service registration needs implementation
- **The device must actually record audio.** Sine wave test tone bridges the gap until PDM is verified working.
- When PDM works, the sine wave generator is simply bypassed (not removed)
- The user is NOT an embedded developer — all code should be well-commented and correct the first time
- The board target `xiao_nrf52840_plus` requires NCS main (Zephyr 4.5+) — current SDK may be too old
- PDM test: record for 10 seconds, extract chunk_00001.bin, play in Audacity
- If PDM fails on first try, fall back to sine wave so the rest of the pipeline can still be tested
