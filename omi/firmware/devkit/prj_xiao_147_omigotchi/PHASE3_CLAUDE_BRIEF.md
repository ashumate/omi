# OmiGotchi — Phase 3 Implementation Brief

**Target:** `omi/firmware/devkit/prj_xiao_147_omigotchi/`
**MCU:** nRF52840 Plus, 256KB RAM, 1MB Flash
**Display:** 1.47" IPS, 172×320, JD9853A driver (5bpp fb = 55KB)
**Mic:** Integrated PDM on XIAO 1.47" board (PDM0: CLK=D0/P0.03, DATA=D1/P0.04)
**Buttons:** BTN_A = D19/P1.15, BTN_B = D15/P0.16
**Framework:** Zephyr RTOS, NCS main / Zephyr 4.5+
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
- `src/omi_protocol.h` — Has `19B20000-...` UUIDs (needs to change to `19B10000-...`)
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

## Phase 3 Goals — Make the Device Actually Record

### Key Design Decisions
1. **Use Omi app UUIDs** — advertise `19B10000` (CV1's service) so the Omi app recognizes it
2. **SD is primary storage** — record to SD, BLE sync deferred to Phase 4
3. **60-second files** — each recording session = one `.omd` file, exactly 60 seconds
4. **Tap-to-record** — physical BTN_A button starts/stops recording (no app dependency)
5. **Status display** — simple on-screen indicators (BLE, battery, memory, recording)
6. **Battery monitor** — real ADC voltage read with thresholds

### What's NOT In This Phase
- ❌ BLE audio streaming to phone (deferred to Phase 4)
- ❌ Opus encoding (raw PCM 16-bit for now)
- ❌ Touch interaction (AXS5106L present but unused)
- ❌ Personality/social battery (Phase 4)
- ❌ Animated sprites / OTA

---

## GATT Service — Use Omi App UUIDs

The Omi app expects `19B10000-E8F2-537E-4F6C-D104768A1214` (CV1 pendant service).

| Char | UUID | Props | Size | Description |
|------|------|-------|------|-------------|
| Audio Data | `19B10001-...` | Notify | ≤20B | PCM audio frames (for future streaming) |
| Audio Codec | `19B10002-...` | Read | 1B | Codec type (0=PCM 16kHz) |
| Speaker | `19B10003-...` | Write/Notify | ≤20B | Not used on Omigotchi (no speaker) |

**Device Status** — reported via Zephyr standard Battery Service (0x180F) and a custom characteristic under `19B10000`:
- `19B10004-...` — Device Status (Notify+Read, 1 byte)
  - Bit 0: REC, Bit 1: CHARGING, Bit 2: BLE_CONN, Bit 3: SD_OK
  - Bit 4: SD_FULL, Bit 5: LOW_BATT, Bit 6: SYNCING, Bit 7: ERROR

**Battery Level** — use Zephyr's built-in Battery Service (0x180F, characteristic 0x2A19) — no custom service needed.

---

## Audio Pipeline

```
BTN_A tap ──▶ State: IDLE→RECORDING or RECORDING→IDLE
                    │
PDM Mic (16kHz, 16-bit) ──┐
Sine Wave (440Hz) ────────┘
                    │
                    ▼
            Audio Ring Buffer (8KB)
                    │
                    ▼
            Flush every 60 seconds
                    │
                    ▼
        /OMIGOTCHI/RECORDING_001.omd  (raw 16-bit PCM, ~720KB)
        /OMIGOTCHI/RECORDING_002.omd
        ...
```

### File Format (`.omd` — 60-second PCM files)

```
RECORDING_001.omd
├── Header (32 bytes):
│   magic: "OMIR" (4B)
│   version: 1 (1B)
│   recording_start_ms: k_uptime_get() (8B)
│   end_duration_ms: 60000 (4B) — exactly 60 seconds
│   battery_mv: voltage at start (2B)
│   sample_rate: 16000 (4B)
│   channels: 1 (1B)
│   bits_per_sample: 16 (1B)
│   reserved (6B)
├── Audio Data:
│   16000 samples/sec × 2 bytes/sample × 1 channel × 60 sec = 1,920,000 bytes
└── Footer (4 bytes):
    checksum: CRC32 of header + audio (4B)
```

### File Naming
- Sequential: `RECORDING_001.omd`, `RECORDING_002.omd`, ...
- On boot, scan existing files and assign next ID
- Max file count: 9999 (enough for many sessions)

### Recording State Machine
```
IDLE (default)
  │ BTN_A pressed
  ▼
RECORDING
  │ 60 seconds elapsed
  │ OR
  │ BTN_A pressed again
  ▼
FINALIZING (write footer, close file)
  │
  ▼
IDLE
```

---

## SD File Layout

```
/OMIGOTCHI/
  RECORDING_001.omd  — 60 seconds of audio (~1.92MB raw PCM)
  RECORDING_002.omd
  ...
  RECORDING_NNN.omd
```

**No session folders, no chunk files** — just flat `.omd` files, each exactly 60 seconds.

---

## Pre-Flight Test (Before Phase 3b)

**Flash and verify BLE works on the real board:**

1. Build a minimal BLE-only test firmware:
```bash
cd omi/firmware/devkit/prj_xiao_147_omigotchi
# Build with only BLE, no display/audio
# Use the existing transport.c pattern with 19B10000 UUID
west build -b xiao_nrf52840_plus --shield seeed_xiao_display_1_47 -DCONF_FILE=prj_omigotchi.conf
west flash
```

2. **Expected result in nRF Connect:**
   - Device appears as **"Omigotchi"**
   - Service `19B10000-E8F2-537E-4F6C-D104768A1214` visible
   - 3+ characteristics visible
   - Tap to connect → connect succeeds
   - Subscribe to `19B10001` → notifications flow

3. **If BLE doesn't work:** Debug BLE stack, advertising, and GATT registration before proceeding.

This confirms the Bluetooth radio works on the physical board before adding audio/SD complexity.

---

## Current File Inventory

```
omi/firmware/devkit/prj_xiao_147_omigotchi/
├── CMakeLists.txt          ← UPDATED: added sd_manager.c, display_status.c; removed social_battery.c, logo.c
├── prj_omigotchi.conf      ← Needs SD/FATFS additions, heap increase
├── xiao_147_omigotchi.overlay  ← Has I2C1 + PDM0, needs SD card SPI + BTN_A config
├── README.md               ← UPDATED
├── OMI_CORE_ARCHITECTURE.md ← FULL SPEC (REFERENCE THIS)
├── OMI_CORE_DIAGRAM.html  ← Visual architecture
├── SOCIAL_BATTERY_SPEC.md ← Reference (social battery deferred)
├── PHASE3_CLAUDE_BRIEF.md ← THIS FILE
├── PHASE3_TEST_PLAN.md    ← Test plan (Omi app integration)
└── src/
    ├── main.c              ← Threading + state machine (needs simplification)
    ├── audio.c             ← Stub (needs ring buffer + PDM driver)
    ├── audio.h             ← Needs ring buffer API
    ├── omi_protocol.c      ← TODO stub (needs full GATT with 19B10000)
    ├── omi_protocol.h      ← UUIDs need to change to 19B10000-...
    ├── board.c             ← Battery read stub (needs real ADC)
    ├── display/
    │   ├── display.c       ← JD9853A driver (WORKING — keep as-is)
    │   ├── display.h       ← API declarations (keep as-is)
    │   └── touch.c         ← AXS5106L driver (WORKING — keep as-is)
    ├── social_battery.c    ← EXISTS — DELETE
    ├── social_battery.h    ← EXISTS — DELETE
    ├── display_status.c    ← NEW — status display module
    └── sd_manager.c        ← NEW — SD card manager
```

---

## Implementation Order (Follow This Sequence)

### Phase 3a — Configuration & SD Card (START HERE)
1. Update `prj_omigotchi.conf` — Add FATFS, disk access, increase heap to 8192
2. Update `xiao_147_omigotchi.overlay` — Add SD card SPI on D6, enable BTN_A
3. Create `src/sd_manager.c` + `src/sd_manager.h` — SD init, FATFS mount, session creation
4. Build & verify SD card mounts at boot
5. Test: create file on SD, write/read bytes

### Phase 3b — BLE GATT (Omi App UUIDs) + PDM
6. **Pre-flight BLE test** — Flash minimal BLE-only build, verify "Omigotchi" appears in nRF Connect
7. Update `omi_protocol.h` — Change UUIDs to `19B10000-...`, add status flags
8. Implement `omi_protocol.c` — Register `19B10000` service with audio data, codec, and status characteristics
9. Test BLE with nRF Connect (service discoverable, characteristics readable/writable)
10. **Implement PDM driver** in `audio.c`:
    - Use `NRFX_PDM` peripheral (overlay already has `&pdm0 { status = "okay"; }`)
    - Double buffer: A (3200B) / B (3200B) for 16kHz mono, 16-bit
    - Callback: `pdm_callback()` copies samples to ring buffer
    - Config: 16000Hz, PDM_EDGE_CLK_ACTIVE_HIGH, PDM_WORD_LENGTH_16
11. **Implement sine wave test tone** (440Hz) in `audio.c`:
    - `generate_sine_wave()` produces 1600 samples/frame at 16kHz
    - During PDM testing, toggle between sine wave and real PDM
12. Test: play `.omd` file in Audacity → should hear 440Hz tone (or real mic)

### Phase 3c — Tap-to-Record + 60s Files
13. Wire BTN_A in `main.c` — tap to start/stop recording
14. Implement 60-second file recording:
    - On BTN_A press: create `RECORDING_XXX.omd`, write header
    - Ring buffer flushes to file every 60 seconds
    - On BTN_A press again or timeout: close file, write footer
15. Verify: record 60 seconds, extract `.omd`, play in Audacity

### Phase 3d — Status Display
16. Create `src/display_status.c` + `src/display_status.h`
17. Status bar, battery bars, memory bar, SD bar, recording dot, BLE icon
18. All drawn with existing `fb_set_pixel()` — no bitmap sprites needed
19. Wire status flags from all subsystems

### Phase 3e — Battery Monitor
20. Update `board.c` — Real `board_read_battery_mv()` (10-bit, 0.6V ref, divisor 3.0)
21. Real `board_is_charging()` using GPIO
22. Wire to Battery Service + display

### Phase 3f — Integration & Clean Up
23. Simplify `main.c` — remove social_battery refs, use new status flags
24. Delete: `social_battery.c`, `social_battery.h`, `logo.c`
25. Verify full build compiles
26. End-to-end test: BTN_A → 60s record → BTN_A → extract `.omd` → Audacity

---

## Memory Budget (Critical — Stay Within Limits)

```
FRAMEBUFFER (5bpp):       55,040 B  — FIXED
CHUNKED SPI BUFFER:       11,008 B  — reduced from 110KB (32 rows × 172 × 2 bytes)
BLE STACK (Zephyr BT):    ~20,000 B
FATFS BUFFERS:            12,288 B  — CONFIG_FATFS_DISK_CACHE_SIZE=12K
AUDIO RING BUFFER:         8,192 B  — 8KB static
PDM DOUBLE BUFFER:         6,400 B  — 2 × 1600 samples × 2 bytes
GATT TABLES:              ~2,000 B  — 19B10000 service + 4 chars + BAS
APP HEAP:                 8,192 B   — CONFIG_HEAP_MEM_POOL_SIZE=8192
KERNEL/BSS/NONINIT:       ~30,000 B
──────────────────────────────────────
TOTAL:                    ~153,120 B  (58% of 256KB)
HEADROOM:                 ~109,024 B  (42%)
```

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

## BTN_A Pin Reference
- D19 = P1.15 = GPIO 47
- Config: `gpio_pin_configure(port, 47, GPIO_INPUT | GPIO_PULL_UP)`
- Tap detection: edge interrupt or debounce in main loop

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
4. `omi/firmware/devkit/src/transport.c` — Reference for 19B10000 GATT service (CV1 pendant)
5. `prj_omigotchi.conf` — Current config (add FATFS)
6. `xiao_147_omigotchi.overlay` — Device tree (add SD SPI + BTN_A)
7. `src/omi_protocol.c` — Stub (replace with 19B10000 GATT)
8. `src/main.c` — Current threading model
9. `src/audio.c` — Current stub (add ring buffer + PDM)
10. `src/board.c` — Current stub (add real ADC)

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

- **The display driver is WORKING** and should NOT be modified beyond adding display_status.c
- **The touch driver is WORKING** but NOT USED in Phase 3 — keep touch.c untouched
- **Use 19B10000 UUIDs** (Omi app's service) — not 19B20000
- **Tap-to-record via BTN_A** — physical button, not app command
- **60-second `.omd` files** — raw PCM 16-bit, one file per recording session
- **SD is primary storage** — no BLE audio streaming in this phase
- **Sine wave test tone** bridges the gap until PDM works
- **Pre-flight BLE test** must pass before adding audio/SD complexity
- The user is NOT an embedded developer — all code should be well-commented and correct the first time
- The board target `xiao_nrf52840_plus` requires NCS main (Zephyr 4.5+) — current SDK may be too old
- PDM test: record for 60 seconds, extract `.omd` file, play in Audacity @ 16kHz mono signed 16-bit
