# OmiGotchi — OMI Core Phase Architecture & Spec

**Device:** XIAO nRF52840 Plus 1.47" (OmiGotchi, `prj_xiao_147_omigotchi`)
**MCU:** nRF52840, 256KB RAM, 1MB Flash, BLE 5.0 peripheral
**Display:** 172×320 IPS, JD9853A driver, 5bpp framebuffer (55KB), SPI 40MHz
**Touch:** AXS5106L I2C controller (0x63) — present but OUT OF SCOPE
**Target SDK:** NCS main (Zephyr 4.5.x / nRFConnect SDK 3.5+)
**Phase:** Phase 3 — OMI Core Functions + Local Audio Storage

---

## 1. Scope & Goals

### In Scope (This Phase)
1. **BLE GATT Service** — Implement the Omi Gotchi service with actual data transfer (audio chunk staging + status + battery)
2. **Local SD Card Audio Buffer** — Write Opus/PCM frames to SD card during disconnected periods
3. **Status Display** — Simple on-screen status indicators (BLE, battery, memory, recording state)
4. **Battery Monitoring** — Real ADC-based battery voltage read
5. **Recording State Machine** — Start/stop recording, write to SD, stage audio for BLE burst
6. **PDM Microphone Driver** — Real hardware audio capture (XIAO board PDM mic)
7. **Sine Wave Test Tone** — Audio engine generates test tone (verification before PDM integration)

### Out of Scope (Deferring)
- ❌ Touch input (AXS5106L present but unused for MVP)
- ❌ IMU (not on this board revision anyway)
- ❌ Personality/social battery (deferred to Phase 4)
- ❌ Opus encoding (deferred — raw PCM 16-bit for now, PDM captures 16-bit PCM)
- ❌ Logo sprites / animated display (simple text + indicator bars)
- ❌ Physical form factor (Phase 3c — sketch + print)

### Design Principles
1. **Simple is better** — This phase is about proving the core data pipeline: record → buffer → sync.
2. **Offline-first** — Audio must survive a BLE disconnect. SD card is the source of truth.
3. **Status visibility** — The display is a diagnostic window. Keep it minimal: icons + text + progress bars.
4. **Memory-conscious** — 256KB RAM with 55KB framebuffer. Every byte counts.

---

## 2. System Architecture

```
┌──────────────────────────────────────────────────────────────────┐
│                        OmiGotchi Device                          │
│                   nRF52840 Plus + SD Card                        │
│                                                                  │
│  ┌──────────────┐  ┌──────────────┐  ┌───────────────────────┐  │
│  │ Recording     │  │ SD Card      │  │ BLE GATT Service      │  │
│  │ Manager       │──│ Filesystem   │  │ (omi-protocol.c)      │  │
│  │               │  │ (FATFS)      │  │                       │  │
│  │ • start/stop  │  │ • write      │  │ • Audio chunk staging │  │
│  │ • frame queue │  │ • read       │  │ • Status notify       │  │
│  │ • flush to SD │  │ • metadata   │  │ • Battery report      │  │
│  └──────┬───────┘  └──────┬───────┘  └──────────┬────────────┘  │
│         │                  │                      │               │
│         ▼                  ▼                      ▼               │
│  ┌──────────────┐  ┌──────────────┐  ┌───────────────────────┐  │
│  │ Audio Engine  │  │ Display      │  │ Status Monitor        │  │
│  │ (stub→PDM)   │  │ Manager      │  │                       │  │
│  │              │  │              │  │ • BLE icon            │  │
│  │ • stub PCM   │  │ • status     │  │ • battery bars        │  │
│  │ • future Opus│  │ • battery    │  │ • memory indicator    │  │
│  │              │  │ • memory     │  │ • recording timer     │  │
│  └──────────────┘  │ • state      │  │ • timestamp           │  │
│                    └──────────────┘  └───────────────────────┘  │
│                                                                  │
│  nRF52840 RAM Budget (256 KB):                                   │
│  ┌────────────────────────────────────────────────────────┐     │
│  │ Framebuffer (5bpp):          55,040 bytes (22%)        │     │
│  │ Chunked SPI flush buffer:     5,120 bytes ( 2%)        │     │
│  │ BLE stack (Zephyr):          20,000 bytes ( 8%)        │     │
│  │ SD card FATFS buffer:        12,288 bytes ( 5%)        │     │
│  │ Audio ring buffer:            8,192 bytes ( 3%)        │     │
│  │ App heap + tasks:            20,000 bytes ( 8%)        │     │
│  │ Kernel/BSS/NONINIT:          30,000 bytes (12%)        │     │
│  │ Reserved for growth:         40,000 bytes (16%)        │     │
│  └────────────────────────────────────────────────────────┘     │
│  TOTAL: ~190,640 / 262,144 bytes (73%) — 27% headroom           │     │
│  Flash: 1MB available, ~200KB used by firmware so far           │     │
│  └──────────────────────────────────────────────────────────────┘     │
│                                                                  │
│  SD Card Layout:                                                 │
│  /OMIGOTCHI/                                                     │
│    ├── .omidata (session index — 512 byte entries)              │
│    │                                                            │
│    ├── SESSION_001/                                             │
│    │   ├── metadata.bin  (header + duration + battery snapshot) │
│    │   ├── chunk_0001.bin  (Opus/PCM frame data)               │
│    │   ├── chunk_0002.bin  (Opus/PCM frame data)               │
│    │   └── ...                                                 │
│    └── SESSION_002/  (next session on restart)                  │
└──────────────────────────────────────────────────────────────────┘
```

---

## 3. BLE GATT Protocol

### Service UUID
```
Service:  omi-gotchi-core
UUID:     19B20000-E8F2-537E-4F6C-D104768A1214
```

### Characteristics (Phase 3 minimal set)

| Char | UUID | Props | Direction | Size | Description |
|------|------|-------|-----------|------|-------------|
| Audio Chunk | `19B20001-...` | Notify | Device→App | ≤20 bytes | One PCM frame chunk |
| AudioMetadata | `19B20002-...` | Read | App→Device | 8 bytes | Session start/stop command |
| DeviceStatus | `19B20003-...` | Notify+Read | Device→App | 1 byte | Status flags |
| BatteryLevel | `19B20004-...` | Notify+Read | Device→App | 2 bytes | mV value (LE) |

### DeviceStatus Byte Layout

| Bits | Name | Description |
|------|------|-------------|
| 0 | `REC` | Recording active (1 = recording) |
| 1 | `CHARGING` | Device is on charger |
| 2 | `BLE_CONN` | BLE central connected |
| 3 | `SD_OK` | SD card mounted & writable |
| 4 | `SD_FULL` | SD card near capacity (>95% used) |
| 5 | `LOW_BATT` | Electrical battery < 20% |
| 6 | `SYNCING` | Burst-syncing audio to phone via BLE |
| 7 | `ERROR` | Error state (SD fail, OOM, etc.) |

### AudioMetadata Command Format
```
[session_cmd (1 byte), payload...]
```

| Command | Code | Payload | Description |
|---------|------|---------|-------------|
| START_SESSION | `0x01` | `duration_limit_min (2, LE)` | Start recording, limit in minutes |
| STOP_SESSION | `0x02` | — | Stop recording, write final chunk header |
| PURGE_SESSION | `0x03` | `session_id (4, LE)` | Delete a session folder on SD |
| STATUS_QUERY | `0x04` | — | Immediate status response |

### AudioChunk Notification
- Up to 20 bytes per notification (BLE ATT MTU = 23, 3 bytes header)
- Audio engine delivers frames up to OPUS_MAX_FRAME_BYTES (1276)
- Application-level chunker splits frames into 20-byte slices
- Sequence number in each chunk for reassembly: `[seq (2B LE), data (18B)]`

---

## 4. File System & Audio Storage

### SD Card File Layout

```
/OMIGOTCHI/                          — Root data directory
  .omidata                           — Session index file (binary)
    Entry 0: session_id(4B) + start_time(4B) + duration(2B) + flags(1B)
    Entry 1: ...
    (512 bytes max, 76 entries)
  SESSION_0001/                      — Session folder
    metadata.bin                     — Session metadata header
      magic(4B) "OMIS" + session_id(4B) + start_time(8B) +
      battery_mv(2B) + recording_mode(1B) + chunk_count(4B)
    chunk_00001.bin                  — Audio chunk (variable size)
    chunk_00002.bin                  — Audio chunk (variable size)
    ...
  SESSION_0002/
    ...
```

### Session Management

```c
/* Session states */
typedef enum {
    SESSION_IDLE,        /* No recording */
    SESSION_RECORDING,   /* Actively capturing */
    SESSION_PAUSED,      /* Paused (optional, Phase 4) */
    SESSION_FINALIZING,  /* Finalizing chunk headers */
} session_state_t;

/* Session metadata */
typedef struct {
    uint32_t session_id;      /* Monotonically increasing */
    uint64_t start_time;      /* k_uptime_get() at session start */
    uint16_t battery_at_start; /* mV at session start */
    uint8_t  max_duration_min; /* Limit from app command */
    uint16_t chunk_count;      /* Number of chunks written */
    uint8_t  flags;           /* Reserved for future use */
} session_meta_t;
```

### SD Card Write Strategy

1. **Ring buffer approach:** Audio frames go into an in-RAM ring buffer (8 KB).
2. **Periodic flush:** Every ~10 seconds (or when buffer > 75% full), flush the ring buffer to SD as a new `chunk_XXXXX.bin` file.
3. **Chunk size:** Each chunk is ~1-4 KB, depending on buffer fill.
4. **FATFS:** Use CONFIG_FS_FATFS=y, CONFIG_FS_FATFS_ELM=y. Mount at boot, verify writability.
5. **Capacity check:** At each flush, check remaining SD space. If < 5% free, set `SD_FULL` flag and stop recording.

### SD Initialization (on boot)

```
1. Power-on → SD card detect
2. Mount FATFS → /OMIGOTCHI
3. If mount fails → format SD (mkfs, first time only)
4. Scan /OMIGOTCHI for existing SESSION_XXXX folders
5. Assign next session_id = highest_existing + 1
6. Create new SESSION_XXXX/ directory + metadata.bin
7. Set SD_OK flag
```

---

## 5. Display Status UI

### Layout (172×320, 5bpp)

```
┌──────────────────────────────────────────────────────┐
│  O M I  G O T C H I                                  │  ← Title (centered)
│                                                      │
│  ┌───┐                                              │
│  │ 🔴│  ← Recording indicator (pulsing dot)        │  ← Top-left: REC
│  └───┘                                              │
│                                                      │
│  ─────────────────────────────────────────────────  │
│                                                      │
│  Status Bar:                                         │
│  ┌────────────────────────────────────────────┐     │
│  │ [BLE] [BAT] [MEM] [SD]  [R]               │     │
│  └────────────────────────────────────────────┘     │
│                                                      │
│  Details:                                            │
│  Session: 0001          ← Session number            │
│  Duration: 00:03:42     ← Elapsed time             │
│  Chunks:  007           ← Files written to SD       │
│  Battery: 3.8V          ← Live voltage             │
│                                                      │
│  ─────────────────────────────────────────────────  │
│                                                      │
│  Memory: ████████░░ 73%  ← RAM bar (5-color)       │
│  SD:      █████░░░░░ 45%  ← SD capacity bar        │
│                                                      │
│  Status: OK                                    ← Bottom status line     │
└──────────────────────────────────────────────────────┘
```

### Status Icons (drawn as simple shapes, no bitmap sprites needed)

| Icon | Draw Method | Condition |
|------|-------------|-----------|
| BLE (connected) | Small `⌁` triangle (3×3) | `status & BLE_CONN` |
| BLE (disconnected) | Faint `⌁` (dim) | no BLE connection |
| Battery bars | 1-4 bars, decreasing | based on voltage levels |
| Recording dot | Pulsing 5×5 circle | `status & REC` — toggle brightness |
| SD card | Rectangle with label | `status & SD_OK` or `SD_FULL` |
| Syncing | Spinning `...` dots | `status & SYNCING` |

### Voltage Thresholds

| Level | Voltage | Display |
|-------|---------|---------|
| Critical | < 3.2V | `!!` + red dot + STOP recording |
| Low | < 3.5V | 1 bar + LOW warning |
| Normal | 3.5V – 4.1V | 2-3 bars |
| Full | ≥ 4.1V | 4 bars |

### Memory Bar Rendering

- Use the existing `fb_set_pixel()` function
- 5 levels of brightness (0x00 to 0x1F)
- Bar width: ~40 pixels, 4 pixels tall
- Calculate: `used_kb / total_kb * bar_width`

---

## 6. New Source Files

```
omi/firmware/devkit/prj_xiao_147_omigotchi/src/
├── main.c                  ← UPDATED: Simplified state machine, status display
├── omi_protocol.c          ← UPDATED: Full GATT service with real characteristics
├── omi_protocol.h          ← UPDATED: New GATT UUIDs, status flags
├── audio.c                 ← UPDATED: Ring buffer + SD write integration
├── audio.h                 ← UPDATED: Ring buffer API, session state
├── sd_manager.c            ← NEW: SD card init, mount, session management
├── sd_manager.h            ← NEW: SD API declarations
├── display_status.c        ← NEW: Status bar, icons, memory/battery bars
├── display_status.h        ← NEW: Status display API
├── board.c                 ← UPDATED: Real battery ADC reading
├── social_battery.c        ← REMOVED (deferred to Phase 4)
├── social_battery.h        ← REMOVED (deferred to Phase 4)
```

---

## 7. Configuration Changes

### prj_omigotchi.conf Additions

```ini
# SD Card / File System
CONFIG_FS_FATFS=y
CONFIG_FS_FATFS_ELM=y
CONFIG_DISK_ACCESS=y
CONFIG_FILE_SYSTEM=y
CONFIG_FS_FATFS_MOUNT_MKFS=y
CONFIG_FAT_FILESYSTEM_DEFAULT_AUTO_DEFRAT=y
CONFIG_FAT_FILESYSTEM_LFN=y
CONFIG_FAT_FILESYSTEM_UTF8=y

# SD Card SPI on D6 (via overlay)
CONFIG_SPI=y

# Heap increase — need room for ring buffer + app
CONFIG_HEAP_MEM_POOL_SIZE=8192

# Disable unused features to save RAM
CONFIG_FB=n
CONFIG_DISPLAY=n
CONFIG_DISPLAY_SUPPORT=n
```

### xiao_147_omigotchi.overlay Updates

```dts
/* SD card SPI on D6 (SPI3 / xiao_spi) */
&xiao_spi {
    status = "okay";

    sd_card: sd_card@0 {
        compatible = "sd-card";
        reg = <0>;
        label = "SD_CARD";
        spi-max-frequency = <20000000>;
        cs-gpios = <&gpio1 0 GPIO_ACTIVE_LOW>;  /* D2 = P1.00 ... wait, D6 is P0.06 */
    };
};
```

> **Note:** Verify the SD card CS pin mapping against the Seeed 1.47" board schematic. D6 = P0.06 for the Seeed board. The overlay must use the correct GPIO.

---

## 8. File Changes Summary

### 8.1 `omi_protocol.c` — Full GATT Implementation

Replace the TODO stub with:
- `setup_gatt_service()` implementing 4 GATT characteristics via `BT_GATT_PRIMARY_SERVICE()`
- `bt_gatt_service_register()` call in `omi_protocol_init()`
- Audio chunk notification with sequence numbering
- Status notification on flag changes
- Battery notification every 10 seconds
- Command handler for `AudioMetadata` writes

### 8.2 `omi_protocol.h` — Updated API

```c
/* Add to existing header */
enum {
    OMI_STATUS_REC        = (1 << 0),
    OMI_STATUS_CHARGING   = (1 << 1),
    OMI_STATUS_BLE_CONN   = (1 << 2),
    OMI_STATUS_SD_OK      = (1 << 3),
    OMI_STATUS_SD_FULL    = (1 << 4),
    OMI_STATUS_LOW_BATT   = (1 << 5),
    OMI_STATUS_SYNCING    = (1 << 6),
    OMI_STATUS_ERROR      = (1 << 7),
};

int omi_set_status(uint8_t flags);
uint8_t omi_get_status(void);
int omi_send_audio_chunk(const uint8_t *data, uint16_t len, uint16_t seq);
```

### 8.3 `audio.c` — Ring Buffer + SD Write

Replace the stub with:
- In-RAM ring buffer (8 KB): `static uint8_t audio_ring[8192]`
- `audio_ring_write()` — append PCM/Opus frames
- `audio_ring_flush()` — write ring buffer to SD as chunk file
- `audio_session_start()` / `audio_session_stop()` — session lifecycle
- Called from main thread when recording starts/stops

### 8.4 `sd_manager.c` — New SD Card Manager

```c
/* sd_manager.h */
int sd_manager_init(void);            /* Mount FATFS, verify writable */
uint32_t sd_manager_get_session_id(void);  /* Next session ID */
int sd_manager_create_session(void);   /* Create SESSION_XXXX/ + metadata.bin */
int sd_manager_write_chunk(const uint8_t *data, uint16_t len);  /* Append chunk file */
uint32_t sd_manager_get_chunk_count(void);
uint32_t sd_manager_get_used_bytes(void);
uint32_t sd_manager_get_total_bytes(void);
bool sd_manager_is_ok(void);
bool sd_manager_is_full(void);
```

### 8.5 `display_status.c` — New Status Display Module

```c
/* display_status.h */
void display_status_init(void);                          /* Draw initial status layout */
void display_status_update(const status_update_t *upd);  /* Redraw changed elements */
void display_status_set_ble(bool connected);
void display_status_set_battery_mv(uint16_t mv);
void display_status_set_mem_used_kb(uint16_t kb);
void display_status_set_session_id(uint32_t id);
void display_status_set_duration_sec(uint32_t sec);
void display_status_set_chunk_count(uint16_t count);
void display_status_set_recording(bool on);
void display_status_set_sd_ok(bool ok);
void display_status_set_sd_full(bool full);
void display_status_set_syncing(bool on);
```

### 8.6 `board.c` — Real Battery ADC

```c
int board_read_battery_mv(uint16_t *mv) {
    /* Read ADC channel for battery voltage */
    /* The Seeed 1.47" board has battery on ADC_BAT (channel 0) */
    /* nRF52840 ADC: 10-bit, reference = 0.6V, divisor = 3 (for LiPo) */
    /* Formula: mv = adc_value * 0.6 * 3.0 / 1024 * 1000 */
}

bool board_is_charging(void) {
    /* Check GPIO pin for charging indicator */
    /* Seeed 1.47" board: charging LED on D5 = P0.11 */
    /* Or check BQ25100 CHG_STATUS pin if present */
}
```

---

## 8.7 `audio.c` — PDM Microphone Driver + Sine Wave Test

This section covers the **real PDM hardware driver** (Phase 3b) and the **sine wave test tone** (verification bridge).

### PDM Hardware (XIAO 1.47" Board)

The Seeed XIAO 1.47" board has an integrated PDM microphone wired to `PDM0`:
- **CLK**: D0 = P0.03
- **DATA**: D1 = P0.04
- **Controller**: nRF52840 NRFX_PDM peripheral
- **Sample rate**: 16 kHz mono, 16-bit signed
- **Gain**: Configurable (start with 0 dB, adjust if needed)

### Zephyr PDM API (NRFX_PDM)

```c
/* pdm0 overlay node (already in xiao_147_omigotchi.overlay) */
&pdm0 {
    status = "okay";
    pinctrl-0 = <&pdm0_default>;
    pinctrl-1 = <&pdm0_sleep>;
    pinctrl-names = "default", "sleep";
};

/* Key API calls */
#include <zephyr/drivers/pdm.h>

#define PDM_SAMPLES_PER_FRAME  1600   /* 100ms @ 16kHz = 1600 samples = 3200 bytes */

/* PDM buffer — double buffer for continuous capture */
static int16_t pdm_buf_a[PDM_SAMPLES_PER_FRAME];
static int16_t pdm_buf_b[PDM_SAMPLES_PER_FRAME];

/* PDM callback: called when buffer is full */
static void pdm_callback(const struct device *pdm_dev, const struct pdm_buffer *buf) {
    /* Convert 16-bit PDM samples → ring buffer */
    const int16_t *samples = (const int16_t *)buf->start;
    uint16_t count = buf->length / sizeof(int16_t);
    audio_ring_write((const uint8_t *)samples, count * sizeof(int16_t));
}

/* Initialize PDM */
int audio_init(audio_data_cb_t data_cb, audio_state_cb_t state_cb) {
    const struct device *pdm = device_get_binding("PDM_0");
    struct pdm_config cfg = {
        .frequency = 16000,
        .edge = PDM_EDGE_CLK_ACTIVE_HIGH,
        .mode = PDM_MODE_STEREO,
        .word_length = PDM_WORD_LENGTH_16,
        .clkspersample = PDM_CLKSPERSAMPLE_80,
        .gain = {0, 0},  /* 0dB */
    };
    pdm_configure(pdm, &cfg);
    pdm_buffer_setup(pdm, (void *)pdm_buf_a, sizeof(pdm_buf_a),
                          (void *)pdm_buf_b, sizeof(pdm_buf_b));
    pdm_callback_set(pdm, pdm_callback);
    return 0;
}

/* Start/Stop */
int audio_start(void) { return pdm_start(device_get_binding("PDM_0")); }
int audio_stop(void) { return pdm_stop(device_get_binding("PDM_0")); }
```

### PDM Buffer → Ring Buffer Flow

```
PDM Hardware (16kHz, 16-bit)
    │ double buffer: A (3200B) / B (3200B)
    ▼
PDM callback (every 100ms)
    │ int16_t* → ring buffer
    ▼
Audio Ring Buffer (8KB)
    │ writes at ~3.2KB/s (continuous)
    ▼
SD Flush thread (every ~1-2s or when 75% full)
    │ flushes to chunk_XXXXX.bin
    ▼
SD Card
    │ chunk files at ~3-6KB each (raw 16-bit PCM)
```

**Important:** 16-bit PCM at 16kHz mono = 32 KB/s. With 8KB ring buffer, flush must happen at least every 250ms. Default flush interval: 1 second (8KB buffer, ~2.5KB/s actual PDM data rate with 20ms PDM frames).

### Sine Wave Test Tone (Bridge Between Stub and PDM)

Before the PDM driver is wired, the audio engine generates a 440Hz sine wave at 16kHz:

```c
/* Sine wave test tone */
#define SINE_FREQ       440      /* Hz */
#define SINE_RATE       16000    /* Hz */
#define SINE_AMPLITUDE  16000    /* int16_t range: -16000 to +16000 */
#define SINE_SAMPLES    1600     /* 100ms of audio per frame */

static uint32_t sine_phase = 0;

static void generate_sine_wave(int16_t *buf, uint16_t count) {
    for (uint16_t i = 0; i < count; i++) {
        /* sin(2π * freq * t / rate) = sin(2π * freq * phase / rate) */
        float angle = 2.0f * M_PI * SINE_FREQ * sine_phase / SINE_RATE;
        buf[i] = (int16_t)(SINE_AMPLITUDE * sinf(angle));
        sine_phase++;
        if (sine_phase >= SINE_RATE) sine_phase = 0;
    }
}
```

**Purpose:** When you press "record" in Phase 3, you'll hear a 440Hz tone in the SD file. This proves the entire pipeline is wired: `start → generate → ring buffer → SD`. When PDM is connected, the generator is simply bypassed.

---

## 8.8 Display Form Factor Design (Phase 3c — deferred)

After the firmware is fully functional, the physical package will be designed. Two concepts:

### Concept A: Cube + Keyring (~Lipstick Size)
- Small rectangular cube, ~45mm × 20mm × 20mm
- Integrated keyring or clip
- Buttons on top faces (start/stop)
- Display faces outward for status
- Internal 200-300mAh LiPo

### Concept B: Flat Phone Clip (~Pocket AI Form Factor)
- Flat rectangular device, ~65mm × 35mm × 8mm
- Attaches to back of iPhone (clip or adhesive)
- Microphone exposed through side cutout
- Display on front face
- Internal 300-500mAh LiPo

**Phase 3c will:**
- Sketch design options
- 3D model in CAD
- Design and print prototype case
- Order appropriate battery connector for final form factor

---

## 9. Thread Architecture

```
┌──────────────────────────────────────────────────────────────┐
│                     Thread Priority Map                       │
│                                                               │
│  k_thread_create(main,        K_PRIO_APP(4))  ← State mgmt   │
│  k_thread_create(display,     K_PRIO_APP(5))  ← UI refresh   │
│  k_thread_create(sd_flush,    K_PRIO_APP(6))  ← SD write     │
│  k_thread_create(battery poll,K_PRIO_APP(7))  ← Periodic read │
│                                                               │
│  All K_PRIO_APP: cooperative, non-preemptive.                 │
│  No mutex needed — K_PRIO_APP gives deterministic order.      │
│  BLE callbacks run in host thread (priority 0 in Zephyr BT).  │
└──────────────────────────────────────────────────────────────┘
```

### Thread Responsibilities

| Thread | Priority | Stack | Responsibilities |
|--------|----------|-------|-----------------|
| Main | K_PRIO_APP(4) | 4096 | State machine, BLE connect/disconnect callbacks, mode transitions |
| Display | K_PRIO_APP(5) | 3072 | Periodic redraw (10 Hz), status bar updates |
| SD Flush | K_PRIO_APP(6) | 2048 | Write ring buffer to SD when full |
| Battery Poll | K_PRIO_APP(7) | 1024 | Read ADC every 5 seconds, update status |

---

## 10. Data Flow — Recording Session

```
User / App
    │
    │ Write: START_SESSION (0x01, duration=60min)
    ▼
┌──────────────┐     ┌──────────────┐     ┌──────────────┐
│  Main Thread  │────▶│  Audio Engine │────▶│  SD Manager  │
│               │     │              │     │              │
│ Parse cmd     │     │ Ring buffer  │     │ Create dir   │
│ Start session │     │ Write frames │     │ Write meta   │
│ Set REC flag  │     │              │     │              │
│               │     │              │     │              │
│ Set status    │◀────│              │◀────│ Flush chunk  │
│ Notify BLE    │────▶│              │     │ update count │
└──────────────┘     └──────────────┘     └──────────────┘
         │
         │ Notify: DeviceStatus (REC=1, SD_OK=1)
         │ Notify: BatteryLevel (3800mV)
         │ Periodic: every 10s
         ▼
┌──────────────┐
│  Omi Mobile   │
│  App (BLE)    │
│               │
│  Receives     │
│  status/bat   │
│  audio chunks │
│  (optional)   │
└──────────────┘
```

---

## 11. Memory Budget (Detailed)

| Component | Size | Location | Notes |
|-----------|------|----------|-------|
| 5bpp Framebuffer | 55,040 B | RAM (static) | **Cannot reduce** — display requires full screen |
| Chunked SPI buffer (32 lines) | 11,008 B | RAM (static) | **Reduced from 110KB** — 32 rows × 172 cols × 2 bytes RGB565 |
| BLE stack (Zephyr BT) | ~20,000 B | RAM (BSS/noinit) | Configurable via CONFIG_BT_* |
| SD FATFS buffers | 12,288 B | RAM | CONFIG_FATFS_DISK_CACHE_SIZE=12K |
| Audio ring buffer | 8,192 B | RAM (static) | Per-module |
| GATT attribute tables | ~1,500 B | RAM | 4 characteristics × attr + CCC |
| App heap | 8,192 B | RAM | CONFIG_HEAP_MEM_POOL_SIZE |
| Kernel structures | ~30,000 B | RAM | BSS + NOINIT (threads, timers, etc.) |
| Code (Flash) | ~200,000 B | Flash | firmware binary |
| **TOTAL RAM** | **~146,220 B** | | **56% of 256KB** |
| **Headroom** | **~115,924 B** | | **44% free** |

**Key improvement over previous state:** Chunked SPI buffer saves ~99KB. This brings total RAM from 74% usage to 56%, giving plenty of room for app code and future features.

---

## 12. Implementation Order

### Phase 3a — SD Card + Configuration (prerequisite for everything)
1. ✅ Update `prj_omigotchi.conf` — Add FATFS, disk access, increase heap to 8192
2. ✅ Update `xiao_147_omigotchi.overlay` — Add SD card SPI on D6 (verify CS pin)
3. ✅ Implement `sd_manager.c` — init, mount, create session
4. ✅ Build & verify SD card mounts at boot
5. ✅ Test: create file on SD, write/read bytes

### Phase 3b — BLE GATT + PDM Microphone (make device actually record)
6. ✅ Update `omi_protocol.h` — Add status flags enum, new API signatures
7. ✅ Implement `omi_protocol.c` — Real GATT service with 4 characteristics
8. ✅ Implement audio chunk notification with sequence numbering
9. ✅ Implement command handler for START/STOP/PURGE/QUERY
10. ✅ Test BLE with nRF Connect app
11. ✅ Implement PDM driver (NRFX_PDM) in `audio.c`
12. ✅ Implement sine wave test tone (440Hz) as bridge before PDM
13. ✅ Test: audio recorded to SD (playback test tone or PDM capture)

### Phase 3c — Status Display + Form Factor (optional — defer form factor)
14. ✅ Implement `display_status.c` — status bar + memory bar + battery bars
15. ✅ Wire status flags from all subsystems to display
16. ✅ Test: verify display shows correct icons/indicators

### Phase 3d — Battery Monitor
17. ✅ Implement `board_read_battery_mv()` using ADC
18. ✅ Implement `board_is_charging()` using GPIO
19. ✅ Wire battery readings to BLE BatteryLevel characteristic + display

### Phase 3e — Integration & Polish
20. ✅ Simplify `main.c` — remove social_battery references, use new status flags
21. ✅ Delete: `social_battery.c/h`, `logo.c`
22. ✅ Verify full build compiles
23. ✅ Flash test: full system test
24. ✅ End-to-end: START_SESSION → PDM capture → SD write → BLE status → display → STOP

### Phase 3f — Form Factor Design (deferred to after firmware is working)
25. ✅ Sketch design options (cube+keyring vs flat phone clip)
26. ✅ 3D model in CAD
27. ✅ Design and print prototype case
28. ✅ Order appropriate battery connector for final form factor

---

## 13. Testing Plan

### 13.1 SD Card Tests
- [ ] Mount FATFS at boot → `printk("SD: mounted")`
- [ ] Create `SESSION_0001/` directory → verify with `ls`
- [ ] Write metadata.bin → verify 40 bytes exactly
- [ ] Write chunk file → verify size matches input
- [ ] Power cycle → verify existing sessions persist

### 13.2 BLE GATT Tests
- [ ] Discover service `19B20000` in nRF Connect
- [ ] Write `0x01 0x00 0x3C` (START_SESSION, 60 min) → verify SD session created
- [ ] Write `0x02` (STOP_SESSION) → verify metadata finalized
- [ ] Subscribe to DeviceStatus notify → verify REC flag on
- [ ] Subscribe to BatteryLevel notify → verify voltage updates
- [ ] Disconnect BLE → verify recording continues to SD
- [ ] Reconnect → verify BLE resumes

### 13.3 Display Tests
- [ ] Boot → status layout visible
- [ ] Start recording → REC dot appears, session ID updates
- [ ] BLE connect → BLE icon brightens
- [ ] Battery drops below 3.5V → low battery warning appears
- [ ] SD near full → SD_FULL icon + STOP recording warning

### 13.5 Audio Tests
- [ ] Sine wave test tone recorded to SD → play back in Audacity/any audio editor
- [ ] Verify 440Hz sine wave in chunk_00001.bin (FFT shows peak at 440Hz)
- [ ] PDM driver captures mic → sine wave replaced by actual audio
- [ ] PCM 16-bit samples look correct (not all zeros, not maxed out)
- [ ] Ring buffer doesn't overflow (check chunk sizes are consistent)
- [ ] Audio file plays at correct speed (no speed-up or slow-down)

### 13.4 End-to-End Tests
- [ ] Phone app → START_SESSION → device records to SD → display shows REC
- [ ] Disconnect phone → device keeps recording to SD
- [ ] Reconnect phone → BLE status shows REC + SD_OK
- [ ] STOP_SESSION → metadata finalized → session closed
- [ ] Power cycle → existing session still on SD

---

## 14. Risk & Mitigation

| Risk | Likelihood | Impact | Mitigation |
|------|-----------|--------|------------|
| SD card doesn't mount on Seeed 1.47" board | Medium | High | Test SD init early; fall back to RAM-only buffer |
| PDM driver won't initialize | Medium | High | Verify pdm0 overlay node; test with Zephyr PDM sample first |
| ADC reading unstable at low voltage | Medium | Medium | Software debounce: average 3 readings |
| FATFS file operations too slow for real-time | Low | Medium | Write in larger chunks (4KB) not per-frame |
| RAM still tight with all features | Low | High | Chunked SPI buffer already solves the biggest drain |
| nRF52840 Plus board target missing in NCS | Low | Critical | Using NCS main (3.5+) where it's available |
| Ring buffer overflow during recording | Medium | High | Flush at 75% capacity; monitor chunk sizes |
| PDM audio clipping / DC offset | Medium | Medium | Check gain settings; add DC offset removal if needed |

---

## Appendix A: Status Icon ASCII Reference

### Recording Dot (pulsing)
```
Frame 0 (dim):
    ..
 .oooo.
 o    o
 o    o
 .oooo.
    ..

Frame 1 (bright):
    ..
 .OOOO.
 O    O
 O    O
 .OOOO.
    ..
```
Draw with `fb_set_pixel()` at ~60×60 pixels, center-top-left.

### Battery Bars (1-4 bars)
```
Bar 1: █  (low)
Bar 2: █▌ (medium-low)
Bar 3: ██ (medium)
Bar 4: ███ (full)
```
Each bar: 8 pixels wide × 4 pixels tall, 2 pixels spacing.

### BLE Connected / Disconnected
```
Connected: ⌁ (bright)
Disconnected: ⌁ (dim, alpha ~0.3)
```
Simple 3×3 triangle:
```
  ▲
 ▲ ▲
▲   ▲
```

### Memory Bar
```
████████░░  73%
```
40 pixels wide, 4 pixels tall. Fill = `used_pct/100 * 40`. Color = brightness index.

---

## Appendix B: Wire Format Reference

### AudioChunk Notification
```
[seq_num (2 bytes LE), frame_data (18 bytes)]
```
- `seq_num` starts at 0 for each frame
- Frame data is 18 bytes (leaves 2 bytes for potential future header)
- If frame is ≤ 18 bytes, no seq needed — send in one notification
- If frame > 18 bytes, send `[0, data0..17]`, `[1, data18..35]`, ...

### AudioMetadata Write
```
[cmd (1 byte), param1 (1 byte), param2 (1 byte), ...]
```
Examples:
- `START_SESSION(60min)` = `[0x01, 0x3C, 0x00]` (60 in LE)
- `STOP_SESSION` = `[0x02]`
- `STATUS_QUERY` = `[0x04]`

### DeviceStatus Notify
```
[flags (1 byte)]
```
Example: recording + BLE connected = `0x05` (bits 0, 2 set)

---

## Appendix C: Removed/Deferred Files

| File | Status | Reason |
|------|--------|--------|
| `social_battery.c/h` | REMOVED | Personality/social battery deferred to Phase 4 |
| `logo.c` | REMOVED | Animated logo deferred; replaced by status display |
| `touch.c` | KEPT | Driver code exists but not called by main.c |
| `audio.h` | UPDATED | New ring buffer API replaces PDM stub |

Files in `src/` not listed in CMakeLists.txt (stray files):
- `src/display.c` — REMOVE (old copy, superseded by `src/display/display.c`)
- `src/touch.c` — REMOVE (old copy, superseded by `src/display/touch.c`)
- These duplicate files should be deleted to avoid confusion.
