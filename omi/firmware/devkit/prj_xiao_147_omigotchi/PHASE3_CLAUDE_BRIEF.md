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

### Audio Pipeline

```
USR1 (BTN_A) tap ──▶ State: IDLE→RECORDING or RECORDING→IDLE
                         │
DMIC Mic (16kHz, 16-bit) ──┐
Sine Wave (440Hz) ────────┘
                         │
                         ▼
                 Audio Ring Buffer (32 KB / 1 second)
                         │
                         ▼
                 Write continuously to SD
                 Saved every 5 seconds (not 60s)
                         │
                         ▼
         /OMIGOTCHI/RECORDING_001.omd  (raw 16-bit PCM, 1.92 MB)
         /OMIGOTCHI/RECORDING_002.omd
         ...
```

### File Format (`.omd` — 60-second PCM files, 1.92 MB each)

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
│   Written continuously, saved every 5 seconds (not once per minute)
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

### Phase 3a — Configuration & SD Card (DONE — Phase 2)
Claude's local branch has:
- `west build` (no `--shield`) — shield is newer than SDK
- FATFS SD card mounted at boot
- 1-second (32 KB) ring buffer
- 60-second `.omd` files, written continuously, saved every 5s
- USR1 button: start/stop recording, tone or mic
- File numbering continues from highest after restart
- Mic failure / no card / early stop: handled

**Remaining Phase 3 tests (listed below in tracker)**

### Phase 3b — BLE GATT (Omi App UUIDs) + PDM

Claude has already built PDM→SD and it works. BLE works in a separate test image. What remains:

6. **Pre-flight BLE test** — Flash minimal BLE-only build, verify "Omigotchi" appears in nRF Connect / LightBlue
7. **GATT with `19B10000` UUIDs** in main firmware (not just test image)
8. **Live streaming** on `19B10001` with Omi's 3-byte packet header (Phase 4, not Phase 3)
9. **Standard Battery Service** `0x180F` in percent (not custom `19B20004` in mV)
10. **Device Information Service** `0x180A` (Phase 4 — needs model name `OmiGotchi DevKit` and FW rev ≥3.0.20)

### Phase 3c — Status Display

Claude's status screen runs without errors but needs visual review. The screen does NOT have:
- Title "OMI GOTCHI"
- Session numbers
- Current recording state indicators

### Phase 3d — Battery Monitor

Battery read code is written but not connected to real battery. No charging detection tested.

### Phase 3f — Integration & Clean Up
23. Simplify `main.c` — remove social_battery refs, use new status flags
24. Delete: `social_battery.c`, `social_battery.h`, `logo.c`
25. Verify full build compiles
26. End-to-end test: BTN_A → 60s record → BTN_A → extract `.omd` → Audacity

---

## Memory Budget (Current — Claude's Build)

```
RAM: 210 KB of 788 KB flash, 178 KB of 256 KB RAM used
Free RAM: ~78 KB
```

**Key memory items:**
- Framebuffer (5bpp): ~55KB
- Ring buffer: 32KB (1 second)
- DMIC double buffer: ~6-8KB
- BLE stack + GATT tables: ~20-25KB
- FATFS buffers: ~12KB
- Kernel/BSS/non-init: varies

---

## DMIC Driver Reference (Zephyr, Not NRFX_PDM)

The XIAO 1.47" board has PDM0 enabled in the overlay. Zephyr uses the **DMIC** API (not `zephyr/drivers/pdm.h`).

Key Zephyr DMIC API:
```c
#include <zephyr/drivers/dmic.h>

const struct device *dmic = device_get_binding("DMIC_0");

struct dmic_config cfg = {
    .clk = DMIC_CLK_FREQ_1_024_MHZ,
    .data = DMIC_DATA_LEFT,
    .channel = {
        {
            .gain = DMIC_GAIN_12_DB,
            .port = {
                .pdms = 0x01,  // PDM data on P0.03
            },
        },
    },
};
dmic_configure(dmic, DMIC_CFG_CLOCK, &cfg);

/* Double buffer for continuous capture */
dmic_buffer_setup(dmic, buf_a, size_a, buf_b, size_b);
dmic_callback_set(dmic, callback_fn);
dmic_start(dmic);
dmic_stop(dmic);
```

Configuration from overlay:
```dts
&dmic0 {
    status = "okay";
    pinctrl-0 = <&dmic0_default>;
    pinctrl-names = "default";
};
```

## Pin Map (Actual Board — Not Brief's Pins)

| Component | Zephyr Node | Signal | Pin |
|---|---|---|---|
| LCD (JD9853A) | `&spi3` | SPI3 | CS=P1.11, DC=P1.10, Reset=P0.28 |
| AXS5106L Touch | `&i2c1` | I2C1 @ 0x63 | SCL=D11, SDA=D12 |
| PDM Mic | `&pdm0` | CLK+DATA | **CLK=P0.02**, **DATA=P0.03** |
| SD Card | `&spi3` | SPI3 | **CS=P1.11** (share with LCD) |
| USR1 (BTN_A) | — | User button | **P1.07** |
| USR2 (BTN_B) | — | User button | **P0.10** (shared with NFC) |
| Alive LED | `led2` | GPIO | P0.20 |
| Battery | ADC0 | 10-bit, 0.6V ref | ADC channel 0 |

> ⚠️ **Critical:** Brief's original pin numbers were wrong. Mic is P0.02/P0.03 (not P0.03/P0.04). SD CS is P1.11 (not P0.06). USR1 is P1.07 (not P1.15). Use Zephyr nodes, not pin numbers.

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
5. `src/audio.c` — Claude's DMIC implementation (read to understand current approach)
6. `src/main.c` — Claude's threading model (read to understand current state machine)
7. `src/board.c` — Battery read code
8. `src/fault.c` — Fault handling
9. `prj_omigotchi.conf` — Current config (Zephyr-specific flags)
10. `xiao_147_omigotchi.overlay` — Device tree (Zephyr nodes, not pin numbers)
11. `src/social_battery.c` — Logic exists, deferred to Phase 4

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

- **The display driver is WORKING** and should NOT be modified beyond adding status indicators
- **The touch driver is WORKING** but NOT USED in Phase 3 — keep touch.c untouched
- **Use 19B10000 UUIDs** (Omi app's service) — not 19B20000
- **Tap-to-record via USR1 (BTN_A on P1.07)** — physical button, not app command
- **60-second `.omd` files** — raw PCM 16-bit, one file per recording session
- **SD is primary storage** — no BLE audio streaming in this phase
- **Zephyr DMIC API** — not `zephyr/drivers/pdm.h` or NRFX_PDM
- **1-second ring buffer (32KB)** — not 8KB (8KB = 0.25s, too short for card delays)
- **Continuous write to SD** — not flush every 60s; saved every 5s
- **Pre-flight BLE test** must pass before adding audio/SD complexity
- **Build without `--shield`** — shield is newer than SDK; use `west build` then copy UF2
- **Pin map:** Mic=P0.02/P0.03, USR1=P1.07, SD CS=P1.11 (all differ from brief's first attempt)
- **File size:** 1.92 MB per 60-second file (not 720 KB)
- **Tone amplitude:** ±8000 (not ±16000) — intentional design for headroom
- Claude's local branch `29820dc1` has the working code — fetch/pull it before working on firmware
