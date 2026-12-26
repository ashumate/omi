# OmiGotchi — Phase 3 Implementation Brief

**Target:** `omi/firmware/devkit/prj_xiao_147_omigotchi/`
**MCU:** nRF52840 Plus, 256KB RAM, 1MB Flash
**Display:** 1.47" IPS, 172×320, JD9853A driver (5bpp fb = 55KB)
**Framework:** Zephyr RTOS, NCS main / Zephyr 4.5+ (board target added after v3.4.3)
**Build:** `west build -b xiao_nrf52840_plus --shield seeed_xiao_display_1_47 -DCONF_FILE=prj_omigotchi.conf`

---

## What Has Already Been Done (Phase 1 & 2)

### Phase 1 — Display & Touch Drivers ✅
- `src/display/display.c` — Full JD9853A raw SPI init sequence, 5bpp framebuffer (55KB), flush converts 5bpp→RGB565 in chunks (32 rows), pushes over SPI at 40MHz
- `src/display/touch.c` — AXS5106L I2C driver (addr 0x63), reads 14-byte reports, parses 12-bit coords
- `src/display/display.h` — All display + touch API declarations

### Phase 2 — BLE Works ✅
- BLE stack initializes and advertises successfully (verified by prior agent)
- `src/omi_protocol.c` — GATT service is a **TODO stub** — `setup_gatt_service()` prints "TODO", `bt_gatt_notify` is commented out
- `src/omi_protocol.h` — UUID definitions exist (`19B20000-...`), characteristic enum defined
- Config: `CONFIG_BT_GATT_DYNAMIC_DB=y` is already set

### Phase 0 — Social Battery (deferred) ✅/📋
- `src/social_battery.c/h` — Core logic exists but is disconnected from actual modes
- **This phase will REMOVE social_battery.c/h** (deferred to Phase 4)

### Other Components (stubs)
- `src/audio.c` — All operations are no-ops. Stub returns 0.
- `src/board.c` — Battery read returns 0, charging check returns false
- `src/display/logo.c` — Blank 5bpp frames
- `src/main.c` — Has threading + state machine but calls undefined functions (`board_is_charging()`, `is_charging()`, `update_social_battery()`)

---

## Phase 3 Goals

Implement the **OMI Core** functionality:
1. **BLE GATT Service** — Real implementation with 4 GATT characteristics (audio chunk, command, status, battery)
2. **SD Card Audio Buffer** — FATFS session management, write audio chunks to SD
3. **Status Display** — Simple on-screen indicators for BLE, battery, memory, recording state
4. **Battery Monitor** — Real ADC voltage read with thresholds

### Out of Scope (DEFERRED)
- ❌ PDM microphone capture
- ❌ Opus encoding
- ❌ Touch interaction
- ❌ Personality/social battery (Phase 4)
- ❌ Animated sprites / OTA

---

## Architecture (Read OMI_CORE_ARCHITECTURE.md for full spec)

### Key Decisions
- **Chunked SPI buffer** saves ~99KB RAM (was 110KB SPI buf, now 11KB chunked 32-row flush)
- **8KB RAM ring buffer** for audio data before writing to SD
- **FATFS on SD card** for offline storage (session survives BLE disconnect)
- **5 status icons:** BLE, battery bars, memory bar, SD capacity, recording dot
- **Memory budget:** ~146KB used / 256KB total (57%) — 43% headroom

### SD File Layout
```
/OMIGOTCHI/
  .omidata           — Session index (512 bytes, 76 entries)
  SESSION_0001/
    metadata.bin     — 40-byte header (magic+session_id+time+battery+chunks)
    chunk_00001.bin  — Audio data (variable size, ~1-4KB)
    chunk_00002.bin  — ...
```

### BLE GATT Service (19B20000-...)
| Char | UUID | Props | Size | Description |
|------|------|-------|------|-------------|
| AudioChunk | 19B20001 | Notify | ≤20B | Frame data, seq-numbered |
| AudioMetadata | 19B20002 | Write | 8B | START/STOP/PURGE/QUERY |
| DeviceStatus | 19B20003 | Notify+Read | 1B | Bit flags |
| BatteryLevel | 19B20004 | Notify+Read | 2B | Voltage in mV (LE) |

### DeviceStatus Flags (1 byte)
```
Bit 0: REC (recording active)
Bit 1: CHARGING (on charger)
Bit 2: BLE_CONN (central connected)
Bit 3: SD_OK (mounted & writable)
Bit 4: SD_FULL (>95% used)
Bit 5: LOW_BATT (<20%)
Bit 6: SYNCING (burst-syncing via BLE)
Bit 7: ERROR (failure state)
```

---

## Current File Inventory

```
omi/firmware/devkit/prj_xiao_147_omigotchi/
├── CMakeLists.txt          ← UPDATED in this session: added sd_manager.c, display_status.c; removed social_battery.c, logo.c
├── prj_omigotchi.conf      ← BLE config good, needs SD/FATFS additions
├── xiao_147_omigotchi.overlay  ← Has I2C1 + PDM0, needs SD card SPI
├── README.md               ← UPDATED in this session
├── OMI_CORE_ARCHITECTURE.md ← Full Phase 3 spec (REFERENCE THIS)
├── OMI_CORE_DIAGRAM.html  ← Visual architecture (in preview pane)
└── src/
    ├── main.c              ← Threading + state machine (needs simplification)
    ├── audio.c             ← Stub (needs ring buffer + SD integration)
    ├── audio.h             ← Needs new ring buffer API
    ├── omi_protocol.c      ← TODO stub (needs full GATT implementation)
    ├── omi_protocol.h      ← UUIDs + new flags/status API
    ├── board.c             ← Battery read stub (needs real ADC)
    ├── display/
    │   ├── display.c       ← JD9853A driver (WORKING — keep as-is)
    │   ├── display.h       ← API declarations (keep as-is)
    │   ├── touch.c         ← AXS5106L driver (WORKING — keep as-is)
    │   └── logo.c          ← Blank stub (DELETE)
    ├── social_battery.c    ← EXISTS — DELETE for Phase 3
    ├── social_battery.h    ← EXISTS — DELETE for Phase 3
    ├── NEW_SESSION_PROMPT.md ← Claude session prompt (keep for reference)
    └── SOCIAL_BATTERY_SPEC.md ← Spec document (keep for reference)
```

---

## Implementation Order (Follow This Sequence)

### Phase 3a — Configuration & SD Card Foundation (START HERE)
1. Update `prj_omigotchi.conf` — Add FATFS, disk access, increase heap to 8192
2. Update `xiao_147_omigotchi.overlay` — Add SD card SPI on D6 (verify CS pin)
3. Create `src/sd_manager.c` + `src/sd_manager.h` — SD init, FATFS mount, session creation
4. Test: verify SD mounts at boot, can create file, write/read bytes

### Phase 3b — BLE GATT Service
5. Update `omi_protocol.h` — Add status flags enum, new API signatures
6. Implement `omi_protocol.c` — Real GATT service with 4 characteristics via `BT_GATT_PRIMARY_SERVICE()` + `bt_gatt_service_register()`
7. Implement audio chunk notification with sequence numbering
8. Implement command handler for AudioMetadata writes
9. Test with nRF Connect app

### Phase 3c — Audio Ring Buffer + SD Integration
10. Update `audio.h` — New ring buffer API (write, flush, session start/stop)
11. Implement `audio.c` — 8KB ring buffer, periodic flush to SD
12. Wire up: `audio_start()` → ring buffer, `audio_stop()` → flush to SD
13. Test: write dummy frames, verify chunks on SD

### Phase 3d — Status Display
14. Create `src/display_status.c` + `src/display_status.h`
15. Implement: status bar, battery bars, memory bar, SD bar, recording dot, BLE icon
16. All drawn with existing `fb_set_pixel()` (no bitmap sprites)
17. Wire status updates from all subsystems

### Phase 3e — Battery Monitor
18. Update `board.c` — Real `board_read_battery_mv()` using ADC (10-bit, 0.6V ref, divisor 3.0)
19. Real `board_is_charging()` using GPIO
20. Wire to BLE BatteryLevel characteristic and display

### Phase 3f — Integration & Clean Up
21. Simplify `main.c` — Remove social_battery references, use new status flags
22. Delete: `src/social_battery.c`, `src/social_battery.h`, `src/display/logo.c`
23. Verify full build compiles
24. Flash test: full system test

---

## Memory Budget (Critical — Stay Within Limits)

```
FRAMEBUFFER (5bpp):       55,040 B  — FIXED, cannot reduce
CHUNKED SPI BUFFER:       11,008 B  — already reduced from 110KB (32 rows × 172 × 2 bytes)
BLE STACK (Zephyr BT):    ~20,000 B — fixed
FATFS BUFFERS:            12,288 B  — CONFIG_FATFS_DISK_CACHE_SIZE=12K
AUDIO RING BUFFER:         8,192 B  — 8KB static
GATT ATTRIBUTE TABLES:    ~1,500 B  — 4 characteristics
APP HEAP:                 8,192 B   — CONFIG_HEAP_MEM_POOL_SIZE=8192
KERNEL/BSS/NONINIT:       ~30,000 B
──────────────────────────────────────
TOTAL:                    ~146,220 B  (56% of 256KB)
HEADROOM:                 ~115,924 B  (44%)
```

**CRITICAL:** If total RAM usage approaches 80%, you MUST reduce the framebuffer chunk size or move some allocations to heap. The 44% headroom is tight but sufficient.

---

## Display Rendering Notes

- 172×320, 5bpp storage (1 byte per pixel, pixel values 0-31)
- `display_get_framebuffer()` returns `uint8_t*` to 55,040-byte fb
- `display_flush()` converts to RGB565 in chunks and pushes over SPI
- Use existing `fb_set_pixel()` function for all drawing (text, icons, bars)
- Status display should be ~30 lines tall, centered, using simple shapes
- Battery bars: 4 vertical bars, each 8×4 pixels, increasing fill
- Memory bar: horizontal, 40 pixels wide, 4 pixels tall, grayscale fill

---

## Key Files to Read First

1. `src/display/display.c` — Reference for pixel drawing (fb_set_pixel, display_flush)
2. `src/display/display.h` — API for display operations
3. `OMI_CORE_ARCHITECTURE.md` — Full spec
4. `prj_omigotchi.conf` — Current config (add FATFS settings)
5. `xiao_147_omigotchi.overlay` — Device tree (add SD SPI)
6. `src/omi_protocol.c` — Current stub (replace with real GATT)
7. `src/main.c` — Current threading model (simplify, remove social_battery refs)
8. `src/audio.c` — Current stub (add ring buffer)
9. `src/board.c` — Current stub (add real battery read)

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

- The display driver is **WORKING** and should NOT be modified beyond adding the new display_status.c module
- The touch driver is **WORKING** but NOT USED in Phase 3 — keep touch.c untouched
- The BLE **stack works** — only the GATT service registration needs implementation
- This is **NOT** a production audio device yet — stub frames as dummy bytes to SD is fine for Phase 3
- The user is NOT an embedded developer — all code should be well-commented and correct the first time
- The board target `xiao_nrf52840_plus` requires NCS main (Zephyr 4.5+) — the current SDK may be too old
- When in doubt about pin mappings, check the Seeed XIAO 1.47" wiki and board schematic
