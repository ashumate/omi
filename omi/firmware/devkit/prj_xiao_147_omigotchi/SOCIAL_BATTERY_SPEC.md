# OmiGotchi — Two-Way Social Battery System
## Spec & Architecture Document

**Device:** XIAO nRF52840 Plus 1.47" (OmiGotchi, devkit `prj_xiao_147_omigotchi`)
**MCU:** nRF52840, 256KB RAM, 1MB Flash, BLE 5.0 peripheral
**Display:** 172×320 IPS, JD9853A driver, 5bpp framebuffer (55KB), SPI 40MHz
**Touch:** AXS5106L I2C controller
**Target SDK:** NCS v3.4.3 / Zephyr 4.x
**App:** Flutter (Omi mobile app) or standalone web BLE app

---

## 1. Overview

This system adds a bidirectional social battery protocol between the OmiGotchi device and the Omi mobile app (or web companion). The social battery represents the user's available social energy — not the electrical battery, not fatigue, but specifically the energy available for social interaction.

The device uses **Spoon Theory** as its mental model: 10 discrete spoons representing available social energy. Users (and the device itself) can send updates back and forth via BLE.

### Key Design Principles

1. **Spoon Theory, not percentage** — 10 discrete spoons, not a smooth 0–100% gauge
2. **Device learns from self-reports** — NVS-stored daily logs establish per-hour baselines
3. **Privacy-first** — BLE broadcast is opt-in; user controls visibility
4. **Introvert and extrovert modes** — different drain/charge dynamics based on personality
5. **No ML on device** — rolling averages in NVS, zero inference compute

---

## 2. GATT Protocol Specification

### Service UUID

The Omigotchi uses its own service UUID, distinct from the CV1/Omi pendant (`19B10000-...`):

```
Service: omi-gotchi
UUID: 19B20000-E8F2-537E-4F6C-D104768A1214
Base suffix: -E8F2-537E-4F6C-D104768A1214
```

The `19B2xxxx` range is allocated for devkit/peripheral devices (OmiGotchi). Audio-capable devices like Omi CV1 use `19B10000`. OpenGlass uses `19B10000` as well.

### Characteristics

| Char | UUID | Property | Direction | Size | Description |
|------|------|----------|-----------|------|-------------|
| Social Battery | `19B20001-...` | Notify + Read | Device → App | 1 byte | Current spoon count (1–10) or percentage |
| Command | `19B20002-...` | Write w/ response | App → Device | variable | Commands from app (see §2.3) |
| Status | `19B20003-...` | Notify + Read | Device → App | 1 byte | Device state flags (see §2.4) |
| Personality | `19B20004-...` | Write + Read | Bi-directional | 2 bytes | Personality config (see §2.5) |
| Baseline | `19B20005-...` | Notify + Read | Device → App | 1 byte | Today's predicted start spoons |

All UUIDs use the suffix `-E8F2-537E-4F6C-D104768A1214`.

### Characteristic Wire Formats

#### Social Battery (`19B20001`) — Notify + Read

**Byte 0:** Current value

```
If bit 7 = 0:  Spoon count (1–10)
If bit 7 = 1:  Percentage (bit 0–6 = 0–127, represents 0–100%)
```

Examples:
- `0x06` → 6 spoons
- `0x80` → 0%
- `0x8C` → 60%

#### Command (`19B20002`) — Write w/ response

**Bytes:** `[command_id, payload...]`

| Command ID | Name | Payload | Response | Description |
|------------|------|---------|----------|-------------|
| `0x01` | `SELF_REPORT_MOOD` | `mood (1 byte, 1–5)` | `0xFF` + `current_spoons` | User reports current mood; device adjusts baseline |
| `0x02` | `SET_CONTEXT` | `activity_type (1), duration_min (2, LE)` | `0xFF` + `new_spoons` | "I'm in a group for 120 min" — sets drain multiplier |
| `0x03` | `SET_PERSONALITY` | `mode (1): 0=introvert,1=extrovert; recharge_rate (1): 1–5` | `0xFF` | Recalibrate drain/charge dynamics |
| `0x04` | `MANUAL_ADJUST` | `direction (1): 0=minus,1=plus; amount (1, 1–10)` | `0xFF` + `new_spoons` | Direct spoon adjustment |
| `0x05` | `QUICK_CHECK` | none | `0xFF` + `spoons` + `timestamp` | Poll current state |
| `0x06` | `PRIVACY_TOGGLE` | `on/off (1)` | `0xFF` | Stop broadcasting social battery |
| `0x07` | `RESET_DAY` | none | `0xFF` + `start_spoons` | Reset to daily baseline |
| `0x08` | `SET_BASELINE_OVERRIDE` | `spoons (1)` | `0xFF` | Manually set today's starting spoons |
| `0x09` | `ACTIVITY_END` | `quality (1, 1–5)` | `0xFF` + `drain_applied` | End a social activity, rate its toll |

#### Status (`19B20003`) — Notify + Read

**Byte 0:** Flags bitfield

| Bit | Name | Description |
|-----|------|-------------|
| 0 | `recording` | Audio capture active |
| 1 | `charging` | Device is charging |
| 2 | `ble_connected` | BLE central connected |
| 3 | `privacy_blocked` | Privacy mode on — not broadcasting |
| 4 | `learning` | Learning model active (≥3 days of data) |
| 5 | `introvert_mode` | Personality mode |
| 6 | `reserved` | — |
| 7 | `low_battery` | Electrical battery < 20% |

#### Personality (`19B20004`) — Write + Read

**Bytes:** `[mode (1), recharge_rate (1)]`

| Byte | Value | Meaning |
|------|-------|---------|
| 0 | 0 | Introvert: drains during social, charges during solitude |
| 0 | 1 | Extrovert: charges during social, drains during solitude |
| 1 | 1–5 | Recovery rate (1 = slow, 5 = fast). Also adjusts how much solitude restores per hour |

### BLE Communication Flow

```
App                         OmiGotchi
 │                            │
 │ ←── Notify (spo=6) ─────── │  Periodic social battery update (every 5s)
 │ Write (cmd=0x01, mood=3) ─→ │  User self-reports mood
 │ ←── Response (sp=5) ─────── │  Device acknowledges, applies drain
 │ ←── Notify (spo=5) ─────── │  Device broadcasts new state
 │                            │
 │ Write (cmd=0x02, grp,120) ─→ │  Start group context for 2h
 │ ←── Response (sp=3) ─────── │  Applied drain, new spoon count
 │                            │
 │ Read (char=status) ──────→ │  Poll device state
 │ ←── Response (flags=0x13) ─ │  recording+ble_connected+learning
```

### Notification Timing

- **Social Battery Notify:** Every 5 seconds when connected (or on any state change)
- **Status Notify:** On any flag change (recording start/stop, charging state change, privacy toggle)
- **Baseline Notify:** Once per day at boot, then when baseline is recalculated
- All notifications use CCC (Client Characteristic Configuration) registration

---

## 3. Firmware Architecture

### File Layout

```
omi/firmware/devkit/prj_xiao_147_omigotchi/src/
├── main.c                  # Updated: BLE init, command handler thread
├── omi_protocol.c          # UPDATED: Full GATT service registration
├── omi_protocol.h          # Updated: New GATT UUIDs, command enum
├── social_battery.c        # UPDATED: Spoon model, NVS learning, personality
├── social_battery.h        # Updated: New types, functions
├── ble_commands.c          # NEW: BLE command handler, response builder
├── ble_commands.h          # NEW: Command parsing, validation
├── social_nvs.c            # NEW: NVS storage for daily logs
├── social_nvs.h            # NEW: Log read/write, baseline computation
├── display/display.c       # UPDATED: draw_spoons() sprite renderer
├── display/display.h       # UPDATED: draw_spoons() declaration
└── display/spoon_sprites.c # NEW: 5bpp spoon sprite data (150 bytes)
```

### 3.1 GATT Service Registration (`omi_protocol.c`)

Implement `setup_gatt_service()` using Zephyr's dynamic GATT database API:

```c
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>

/* 128-bit UUIDs */
#define OMI_GOTCHI_SERVICE_UUID \
    BT_UUID_128_ENCODE(0x19B20000, 0xE8F2, 0x537E, 0x4F6C, 0xD104768A1214)

#define OMI_GOTCHI_CHAR_SOCIAL_UUID  \
    BT_UUID_128_ENCODE(0x19B20001, 0xE8F2, 0x537E, 0x4F6C, 0xD104768A1214)
#define OMI_GOTCHI_CHAR_CMD_UUID     \
    BT_UUID_128_ENCODE(0x19B20002, 0xE8F2, 0x537E, 0x4F6C, 0xD104768A1214)
#define OMI_GOTCHI_CHAR_STATUS_UUID  \
    BT_UUID_128_ENCODE(0x19B20003, 0xE8F2, 0x537E, 0x4F6C, 0xD104768A1214)
#define OMI_GOTCHI_CHAR_PERSONALITY_UUID  \
    BT_UUID_128_ENCODE(0x19B20004, 0xE8F2, 0x537E, 0x4F6C, 0xD104768A1214)
#define OMI_GOTCHI_CHAR_BASELINE_UUID  \
    BT_UUID_128_ENCODE(0x19B20005, 0xE8F2, 0x537E, 0x4F6C, 0xD104768A1214)

/* Global characteristic handles */
static struct bt_gatt_attr *gatt_char_social;
static struct bt_gatt_attr *gatt_char_cmd;
static struct bt_gatt_attr *gatt_char_status;
static struct bt_gatt_attr *gatt_char_personality;
static struct bt_gatt_attr *gatt_char_baseline;

/* Characteristic value buffers */
static uint8_t char_social_val = 6;       /* default: 6 spoons */
static uint8_t char_status_val = 0;       /* no flags set */
static uint8_t char_personality[2] = { 0, 3 }; /* introvert, rate 3 */
static uint8_t char_baseline_val = 6;     /* default start */

/* CCC handler for social battery notify */
static void social_battery_ccc_cfg_changed(
    const struct bt_gatt_attr *attr, uint16_t value)
{
    /* Value: BT_GATT_CCC_NOTIFY = 0x0001 */
    if (value == BT_GATT_CCC_NOTIFY) {
        printk("Social battery notifications enabled\n");
    } else {
        printk("Social battery notifications disabled\n");
    }
}
```

Service attributes (using Zephyr's GATT attribute array):

```c
static struct bt_gatt_attr omi_gotchi_svc_attrs[] = {
    /* Service declaration */
    BT_GATT_PRIMARY_SERVICE(OMI_GOTCHI_SERVICE_UUID),

    /* Social Battery: Notify + Read */
    BT_GATT_CHARACTERISTIC(OMI_GOTCHI_CHAR_SOCIAL_UUID,
                           BT_GATT_CHR_NOTIFY | BT_GATT_CHR_READ,
                           BT_GATT_PERM_READ,
                           NULL, on_social_write,
                           &char_social_val),
    BT_GATT_CCC(social_battery_ccc_cfg_changed,
                BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),

    /* Command: Write w/ response */
    BT_GATT_CHARACTERISTIC(OMI_GOTCHI_CHAR_CMD_UUID,
                           BT_GATT_CHR_WRITE_WO_RESP | BT_GATT_CHR_WRITE,
                           BT_GATT_PERM_WRITE,
                           on_command_read, on_command_write,
                           NULL),
    BT_GATT_CCC(NULL, BT_GATT_PERM_NONE),  /* no CCC for write-only */

    /* Status: Notify + Read */
    BT_GATT_CHARACTERISTIC(OMI_GOTCHI_CHAR_STATUS_UUID,
                           BT_GATT_CHR_NOTIFY | BT_GATT_CHR_READ,
                           BT_GATT_PERM_READ,
                           NULL, on_status_write,
                           &char_status_val),
    BT_GATT_CCC(NULL, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),

    /* Personality: Write + Read */
    BT_GATT_CHARACTERISTIC(OMI_GOTCHI_CHAR_PERSONALITY_UUID,
                           BT_GATT_CHR_READ | BT_GATT_CHR_WRITE,
                           BT_GATT_PERM_READ | BT_GATT_PERM_WRITE,
                           on_personality_read, on_personality_write,
                           char_personality),

    /* Baseline: Notify + Read */
    BT_GATT_CHARACTERISTIC(OMI_GOTCHI_CHAR_BASELINE_UUID,
                           BT_GATT_CHR_NOTIFY | BT_GATT_CHR_READ,
                           BT_GATT_PERM_READ,
                           NULL, on_baseline_write,
                           &char_baseline_val),
    BT_GATT_CCC(NULL, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
};

static struct bt_gatt_svc omi_gotchi_service =
    BT_GATT_SERVICE(omi_gotchi_svc_attrs);
```

Characteristic handlers:

```c
/* Write handler for Command characteristic */
static int on_command_write(const struct bt_gatt_attr *attr,
                            const void *buf, uint16_t len,
                            uint16_t offset, uint8_t flags)
{
    ARG_UNUSED(offset);
    ARG_UNUSED(flags);

    if (len < 1) return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);

    uint8_t cmd_id = ((const uint8_t *)buf)[0];
    int ret = process_ble_command(cmd_id, (const uint8_t *)buf + 1, len - 1);

    if (ret >= 0) {
        /* Send response: 0xFF + result bytes */
        uint8_t resp[8] = { 0xFF };
        uint8_t resp_len = 1;
        build_command_response(cmd_id, ret, resp + 1, &resp_len);
        bt_gatt_notify(NULL, gatt_char_cmd, resp, resp_len);
    }

    return ret;
}

/* Periodic notification timer (5s) */
static struct k_timer social_notify_timer;
static void social_notify_timer_handler(struct k_timer *dummy)
{
    ARG_UNUSED(dummy);
    if (char_social_val != social_battery_get_percent()) {
        char_social_val = social_battery_get_percent();
        bt_gatt_notify(NULL, gatt_char_social,
                       &char_social_val, sizeof(char_social_val));
    }
}
```

### 3.2 Social Battery Engine (`social_battery.c`)

Replace the current percentage-based model with discrete spoons:

```c
#include "social_battery.h"
#include "social_nvs.h"
#include "omi_protocol.h"
#include <zephyr/kernel.h>
#include <string.h>

/* Spoon model: 10 spoons total */
#define MAX_SPOONS          10
#define MIN_SPOONS           0
#define DEFAULT_START_SPOONS 7

/* Personality model */
typedef enum {
    PERSONALITY_INTROVERT = 0,
    PERSONALITY_EXTROVERT = 1,
} personality_mode_t;

/* Activity drain rates (spoons per interaction) */
typedef struct {
    uint8_t drain_per_interact;    /* spoons lost per social interaction */
    uint8_t spoons_per_hour_rest;  /* spoons restored per hour of solitude */
    uint8_t forced_interaction_cost; /* extra drain when acting against type */
    uint8_t recovery_boost;        /* multiplier on recovery during optimal activity */
} personality_config_t;

static uint8_t current_spoons = DEFAULT_START_SPOONS;
static personality_mode_t personality = PERSONALITY_INTROVERT;
static uint8_t recharge_rate = 3; /* 1–5 */
static bool is_recording = false;
static bool is_charging = false;
static bool privacy_blocked = false;
static bool learning_active = false;

/* Personality presets */
static const personality_config_t personality_table[] = {
    /* INTROVERT: drains during social, recharges during solitude */
    {
        .drain_per_interact    = 1,
        .spoons_per_hour_rest  = 1,
        .forced_interaction_cost = 1,
        .recovery_boost        = 2,
    },
    /* EXTROVERT: recharges during social, drains during solitude */
    {
        .drain_per_interact    = 0,  /* extroverts gain during interaction */
        .spoons_per_hour_rest  = 0,  /* solitude drains */
        .forced_interaction_cost = 0,
        .recovery_boost        = 1,
    },
};

/* Current activity context (set via BLE command) */
typedef enum {
    ACTIVITY_NONE = 0,
    ACTIVITY_SOLE,
    ACTIVITY_ONE_ON_ONE,
    ACTIVITY_GROUP,
    ACTIVITY_FORCED,    /* networking, work call, etc. */
    ACTIVITY_REST,
} activity_type_t;

static activity_type_t current_activity = ACTIVITY_NONE;
static uint32_t activity_start_time = 0;
static uint32_t activity_duration_min = 0;
```

Key functions:

```c
void social_battery_init(void)
{
    /* Load personality config */
    social_battery_set_personality(personality, recharge_rate);

    /* Load NVS learning data */
    learning_active = social_nvs_has_baselines();

    if (learning_active) {
        /* Predict today's start spoons from historical data */
        current_spoons = social_nvs_predict_start_spoons();
        char_baseline_val = current_spoons;
    } else {
        current_spoons = DEFAULT_START_SPOONS;
    }

    current_spoons = CLAMP(current_spoons, MIN_SPOONS, MAX_SPOONS);

    /* Start periodic BLE notification timer */
    k_timer_init(&social_notify_timer, social_notify_timer_handler, NULL);
    k_timer_start(&social_notify_timer, K_SECONDS(5), K_SECONDS(5));

    printk("Social battery: %d/%d spoons (learning: %s)\n",
           current_spoons, MAX_SPOONS,
           learning_active ? "yes" : "no");
}

void social_battery_drain_spoons(uint8_t amount)
{
    if (amount == 0) return;
    const personality_config_t *p = &personality_table[personality];

    if (personality == PERSONALITY_INTROVERT) {
        if (current_activity == ACTIVITY_GROUP) {
            /* Group interactions drain faster for introverts */
            amount += p->forced_interaction_cost;
        }
    } else { /* EXTROVERT */
        /* Extroverts lose spoons during solitude */
        if (current_activity == ACTIVITY_SOLE || current_activity == ACTIVITY_NONE) {
            amount = 1; /* minimum solitude drain */
        }
    }

    current_spoons = MAX(MIN_SPOONS, current_spoons - amount);
    on_spoon_change();
}

void social_battery_charge_spoons(uint8_t amount)
{
    if (amount == 0) return;

    /* Recharge rate scales the amount */
    amount = (amount * recharge_rate) / 5;

    if (personality == PERSONALITY_INTROVERT) {
        /* Recovery boost for optimal activities */
        if (current_activity == ACTIVITY_REST || current_activity == ACTIVITY_SOLE) {
            amount *= personality_table[0].recovery_boost;
        }
    }

    current_spoons = MIN(MAX_SPOONS, current_spoons + amount);
    on_spoon_change();
}

void social_battery_set_personality(personality_mode_t mode, uint8_t rate)
{
    if (mode >= PERSONALITY_INTROVERT && mode <= PERSONALITY_EXTROVERT) {
        personality = mode;
        recharge_rate = CLAMP(rate, 1, 5);
        /* Update GATT personality characteristic */
        char_personality[0] = mode;
        char_personality[1] = rate;
    }
}

void social_battery_set_context(activity_type_t type, uint32_t duration_min)
{
    current_activity = type;
    activity_start_time = k_uptime_get();
    activity_duration_min = duration_min;
}

void social_battery_end_context(void)
{
    /* Apply any duration-based drain/charge */
    uint32_t elapsed_min = (k_uptime_get() - activity_start_time) / 60000;
    if (elapsed_min > 0) {
        const personality_config_t *p = &personality_table[personality];
        uint32_t duration = MIN(elapsed_min, activity_duration_min);

        if (personality == PERSONALITY_INTROVERT) {
            if (current_activity == ACTIVITY_GROUP) {
                /* Introvert: drain 1 spoon per 30 min of group */
                uint8_t drain = (uint8_t)(duration / 30);
                social_battery_drain_spoons(drain);
            }
        } else {
            /* Extrovert: charge during group, drain during solitude */
            if (current_activity == ACTIVITY_GROUP) {
                uint8_t charge = (uint8_t)(duration / 30);
                social_battery_charge_spoons(charge);
            }
        }
    }

    current_activity = ACTIVITY_NONE;
    activity_duration_min = 0;
}
```

### 3.3 NVS Learning Model (`social_nvs.c`)

Non-volatile storage for daily logs. Each log entry is compact to fit within the nRF52's NVS capacity.

```c
/* NVS log entry: 7 bytes */
struct social_log_entry {
    uint32_t timestamp;   /* epoch seconds (LE) */
    uint8_t  activity: 3; /* activity type (3 bits: 0–7) */
    uint8_t  self_mood: 3; /* self-report mood 1–5 (3 bits) */
    uint8_t  spoons_after: 4; /* spoons after interaction (4 bits: 0–15) */
    uint8_t  is_workday: 1; /* 1 = weekday */
};

/* NVS key IDs */
#define NVS_KEY_LOG     1   /* social log entries */
#define NVS_KEY_BASELINE 2  /* daily baseline: start_spoons + date */
#define NVS_KEY_PERSONALITY 3 /* personality config: mode + rate */

/* NVS configuration: max 7 entries per sector, sector size = 4096 bytes */
#define MAX_LOG_ENTRIES   100  /* ~700 bytes in NVS */
#define LOOKBACK_DAYS     30
```

Key functions:

```c
/* Store a log entry */
int social_nvs_log_event(activity_type_t activity, uint8_t mood,
                         uint8_t spoons_remaining);

/* Predict today's starting spoons from historical data */
uint8_t social_nvs_predict_start_spoons(void);

/* Get baseline for a specific hour of day */
uint8_t social_nvs_get_hour_baseline(uint8_t hour);

/* Check if we have enough data for learning */
bool social_nvs_has_baselines(void);

/* Calculate current hour-of-day adjustment */
int8_t social_nvs_get_hour_adjustment(uint8_t current_hour);

/* Persist personality config */
int social_nvs_store_personality(personality_mode_t mode, uint8_t rate);

/* Load personality config from NVS */
void social_nvs_load_personality(personality_mode_t *mode, uint8_t *rate);
```

Learning algorithm (zero compute at runtime):

1. **On log_event()**: Append entry to NVS ring buffer (oldest entries evicted when full)
2. **On predict_start_spoons()**:
   - Query all NVS entries
   - Filter for entries from the same day-of-week, same hour range (within 2 hours)
   - Average the `spoons_after` values → this is today's starting prediction
   - If fewer than 3 data points, return `DEFAULT_START_SPOONS`
3. **On SELF_REPORT_MOOD**:
   - Log the event with the user's self-report
   - Trigger baseline recalculation
   - Notify app of new baseline

### 3.4 BLE Command Handler (`ble_commands.c`)

```c
#include "ble_commands.h"

/* Process a received BLE command, return result or error */
int process_ble_command(uint8_t cmd_id, const uint8_t *payload, uint16_t len)
{
    switch (cmd_id) {
    case CMD_SELF_REPORT_MOOD:
        return handle_self_report(payload, len);
    case CMD_SET_CONTEXT:
        return handle_set_context(payload, len);
    case CMD_SET_PERSONALITY:
        return handle_set_personality(payload, len);
    case CMD_MANUAL_ADJUST:
        return handle_manual_adjust(payload, len);
    case CMD_QUICK_CHECK:
        return handle_quick_check(payload, len);
    case CMD_PRIVACY_TOGGLE:
        return handle_privacy_toggle(payload, len);
    case CMD_RESET_DAY:
        return handle_reset_day(payload, len);
    case CMD_SET_BASELINE_OVERRIDE:
        return handle_baseline_override(payload, len);
    case CMD_ACTIVITY_END:
        return handle_activity_end(payload, len);
    default:
        return -EINVAL;
    }
}
```

### 3.5 Spoon Sprite Renderer (`display/spoon_sprites.c` + `display.c`)

150 bytes of 5bpp sprite data for 10 spoons, each 5×3 pixels.

**Sprite layout** (5bpp, row-major):
```
Each spoon is 5 wide × 3 tall = 15 bytes
```

Frame 0 (empty/held spoon — golden color):
```
Pixel row by row (5 pixels per row, stored as 5bpp index):
Row 0: . X X X .  (empty, gold, gold, gold, empty)
Row 1: . X O O X  (empty, gold, circle, circle, empty)  ← spoon bowl
Row 2: . . . . .  (empty)
Row 3: . . X X .  (empty, stem start, stem start, empty)
Row 4: . . X X .  (stem)
Row 5: . . X X .  (stem end)
Row 6: . . X X .  (stem bottom)
Row 7: . . . . .  (empty)
Row 8: . . . . .  (empty)
```

Since the display is 5bpp with `fb_set_pixel()` already working, the renderer uses a sparse approach:

```c
/* Spoon pixel positions in 5bpp framebuffer coordinates */
/* Spoon bowl: arc shape at row 1, cols 1–3 */
/* Spoon stem: vertical at cols 2–3, rows 3–6 */

#define SPOON_WIDTH  7
#define SPOON_HEIGHT 9
#define SPOON_X_OFFSET 0
#define SPOON_Y_OFFSET 0

/* Spoon "on" pixels (row, col) relative to spoon origin */
static const struct { int row; int col; } spoon_pixels_on[] = {
    /* Bowl (arc) */
    { 1, 1 }, { 1, 2 }, { 1, 3 },
    { 2, 1 },                    { 2, 3 },  /* bowl sides */
    { 3, 1 }, { 3, 2 }, { 3, 3 },  /* bowl bottom */
    /* Stem */
    { 4, 2 }, { 4, 3 },
    { 5, 2 }, { 5, 3 },
    { 6, 2 }, { 6, 3 },
};

#define SPOON_PIXEL_COUNT ARRAY_SIZE(spoon_pixels_on)

void draw_spoons(uint8_t count, int x_start, int y_start, int spacing_x, int spacing_y)
{
    uint8_t *fb = display_get_framebuffer();
    uint8_t gold_color = 0x18;   /* ~75% brightness */
    uint8_t dim_color  = 0x08;   /* ~25% brightness */

    for (uint8_t i = 0; i < 10; i++) {
        int x = x_start + (i % 5) * spacing_x;
        int y = y_start + (i / 5) * spacing_y;
        uint8_t color = (i < count) ? gold_color : dim_color;

        for (int p = 0; p < SPOON_PIXEL_COUNT; p++) {
            int pr = spoon_pixels_on[p].row;
            int pc = spoon_pixels_on[p].col;
            fb_set_pixel(fb, x + pc, y + pr, color);
        }
    }

    fb_dirty = true;
}
```

### 3.6 Main Thread Updates (`main.c`)

```c
/* In main thread, add BLE command dispatch */
static void main_thread_entry(void *p1, void *p2, void *p3)
{
    social_battery_init();

    while (1) {
        /* ... existing touch handling ... */

        /* ... existing charging detection ... */

        /* Process any pending BLE commands */
        /* (Handled via GATT write callback in ble_commands.c) */

        /* End activity context if duration expired */
        social_battery_check_context_expiry();

        /* Update social battery based on mode */
        if (current_mode == MODE_RECORDING) {
            /* Recording = social interaction → drain 1 spoon per interaction */
            /* This is debounced: only drain once per N seconds */
        }

        /* Check charging → charge social battery during idle charging */
        if (is_charging && current_mode == MODE_IDLE) {
            social_battery_charge_spoons(1);  /* 1 spoon per charge cycle */
        }

        k_sleep(K_MSEC(100));
    }
}
```

---

## 4. Mobile App Integration

### 4.1 Integration Path: Flutter Omi App

The Omi mobile app already has a BLE stack via `react-native-ble-plx` on React Native and native CoreBluetooth on iOS. For the Omigotchi, we add a new device type and a companion panel.

#### 4.1.1 New Device Type

Add to `app/lib/utils/enums.dart`:

```dart
enum DeviceType {
    omi,
    openglass,
    appleWatch,
    plaud,
    bee,
    fieldy,
    friendPendant,
    limitless,
    raybanMeta,
    omigotchi,        // NEW
}
```

#### 4.1.2 BLE Service Discovery

The existing `DeviceProvider` scans for devices via `device_locator.dart`. Add Omigotchi service UUID to the scan filter:

```dart
// In device_locator.dart or a new omigotchi_locator.dart
const String omiGotchiServiceUUID = '19b20000-e8f2-537e-4f6c-d104768a1214';
const String omiGotchiCharSocialUUID = '19b20001-e8f2-537e-4f6c-d104768a1214';
const String omiGotchiCharCmdUUID = '19b20002-e8f2-537e-4f6c-d104768a1214';
const String omiGotchiCharStatusUUID = '19b20003-e8f2-537e-4f6c-d104768a1214';
const String omiGotchiCharPersonalityUUID = '19b20004-e8f2-537e-4f6c-d104768a1214';
const String omiGotchiCharBaselineUUID = '19b20005-e8f2-537e-4f6c-d104768a1214';
```

#### 4.1.3 New Provider: `SocialBatteryProvider`

```dart
// app/lib/providers/social_battery_provider.dart

class SocialBatteryProvider extends ChangeNotifier {
    BtDevice? _device;
    double _spoonCount = 7.0;  // 0–10
    bool _privacyBlocked = false;
    bool _learningActive = false;
    bool _isIntrovert = true;
    int _baselineSpoons = 7;
    DateTime? _lastUpdate;

    double get spoonCount => _spoonCount;
    bool get privacyBlocked => _privacyBlocked;
    bool get learningActive => _learningActive;
    bool get isIntrovert => _isIntrovert;
    int get baselineSpoons => _baselineSpoons;

    /// Connect to Omigotchi device and subscribe to social battery
    Future<void> connect(BtDevice device) async {
        _device = device;
        // Subscribe to characteristic notifications
        // Start periodic polling
    }

    /// Disconnect and unsubscribe
    Future<void> disconnect() async { ... }

    /// Send self-report mood (1–5)
    Future<void> selfReportMood(int mood) async {
        // Write to command characteristic: [0x01, mood]
        // Parse response for new spoon count
    }

    /// Set social context/activity
    Future<void> setContext(String activityType, int durationMinutes) async {
        // Write to command characteristic: [0x02, activity_type, duration_hi, duration_lo]
    }

    /// Toggle privacy mode
    Future<void> togglePrivacy(bool blocked) async {
        // Write to command characteristic: [0x06, blocked ? 1 : 0]
    }

    /// Set personality mode
    Future<void> setPersonality(bool isIntrovert, int rechargeRate) async {
        // Write to personality characteristic: [mode, rate]
    }

    /// Direct spoon adjustment
    Future<void> adjustSpoons(int direction, int amount) async {
        // Write to command characteristic: [0x04, direction, amount]
    }

    /// Called when social battery notification arrives
    void onSocialBatteryUpdate(int spoons) {
        _spoonCount = spoons.toDouble();
        _lastUpdate = DateTime.now();
        notifyListeners();
    }

    /// Called when status notification arrives
    void onStatusUpdate(int flags) {
        _privacyBlocked = (flags & 0x08) != 0;
        _learningActive = (flags & 0x10) != 0;
        _isIntrovert = (flags & 0x20) != 0;
        notifyListeners();
    }

    /// Called when baseline notification arrives
    void onBaselineUpdate(int spoons) {
        _baselineSpoons = spoons;
        notifyListeners();
    }
}
```

#### 4.1.4 UI: Social Battery Panel

Add a new page/panel in the Flutter app:

```
app/lib/pages/social_battery/
├── social_battery_page.dart      # Full-page social battery view
├── widgets/
│   ├── spoon_grid.dart           # 2×5 grid of spoon icons
│   ├── mood_reporter.dart        # Self-report mood (1–5 slider)
│   ├── context_setter.dart       # Activity type selector
│   ├── personality_panel.dart    # Introvert/extrovert toggle
│   ├── baseline_display.dart     # Today's predicted start spoons
│   └── privacy_toggle.dart       # Privacy mode switch
└── social_battery_provider.dart  # State management
```

**Spoon Grid Widget:**
```dart
class SpoonGrid extends StatelessWidget {
    final double spoons;

    SpoonGrid({required this.spoons});

    @override
    Widget build(BuildContext context) {
        return Row(
            mainAxisAlignment: MainAxisAlignment.spaceEvenly,
            children: List.generate(10, (i) {
                final int spoonIndex = i + 1;
                final bool isHeld = spoonIndex <= spoons.round();
                final double opacity = isHeld ? 1.0 : 0.2;
                return AnimatedOpacity(
                    opacity: opacity,
                    duration: Duration(milliseconds: 300),
                    child: Icon(
                        Icons.spoon_rounded,
                        color: isHeld ? Colors.amber : Colors.grey,
                        size: 48,
                    ),
                );
            }),
        );
    }
}
```

### 4.2 Standalone Web BLE Companion (Alternative)

For early testing or non-phone use, a lightweight web BLE app can communicate directly with the Omigotchi:

```
web/omigotchi-companion/
├── index.html                    # Single-page app
├── src/
│   ├── ble_client.js             # BLE connection, characteristic handling
│   ├── social_battery.js         # Spoon model, UI rendering
│   ├── commands.js               # Command encoding
│   └── styles.css                # Dark-themed UI
└── AGENTS.md                     # Build/run instructions
```

This web app uses the Web Bluetooth API directly, no native dependencies. It connects to `Omigotchi` BLE device and subscribes to the social battery characteristic.

---

## 5. Configuration

### 5.1 Firmware Config (`prj_omigotchi.conf`)

Additions needed:

```ini
# NVS for social battery learning
CONFIG_NRF_NVS=y
CONFIG_NRF_NVS_SLOTS=2
CONFIG_NRF_NVS_PAGE_SIZE=4096
CONFIG_FLASH=y
CONFIG_FLASH_MAP=y

# GATT notifications timer
CONFIG_TIMER=y
```

### 5.2 App Permissions (Flutter)

No new permissions needed — the app already has `NSBluetoothAlwaysUsageDescription` / `BLUETOOTH_SCAN` / `BLUETOOTH_CONNECT`.

### 5.3 CMakeLists.txt

```cmake
# In omi/firmware/devkit/prj_xiao_147_omigotchi/CMakeLists.txt

zephyr_library_sources(src/ble_commands.c)
zephyr_library_sources(src/social_nvs.c)
zephyr_library_sources(src/display/spoon_sprites.c)
```

---

## 6. Data Flow Diagram

```
┌─────────────────────────────────────────────────────────────────┐
│                        Omi Mobile App                           │
│                                                                 │
│  ┌─────────────┐  ┌──────────────┐  ┌──────────────────────┐   │
│  │ Social       │  │ Mood Reporter│  │ Context Setter       │   │
│  │ Battery      │  │ (1–5 slider) │  │ (activity type +     │   │
│  │ Provider     │  └──────────────┘  │  duration)            │   │
│  │              │                    └──────────────────────┘   │
│  │ Spoon Grid   │                                                 │
│  │ Baseline     │  ┌──────────────┐                              │
│  │ Display      │  │ Personality  │                              │
│  │ Privacy      │  │ Panel        │                              │
│  │ Toggle       │  └──────────────┘                              │
│  └─────────────┘                                                 │
│         │            │                  │                        │
│         └────────────┴──────────────────┘                        │
│                              BLE                                  │
└─────────────────────────────────────────────────────────────────┘
                              │
                   ┌──────────┴──────────┐
                   │  GATT Characteristics│
                   │                       │
                   │  Social Battery (N)   │ ←── [spo=6] every 5s
                   │  Command (W)          │ →── [0x01, mood=3]
                   │  Status (N+R)         │ ←── [flags=0x13]
                   │  Personality (RW)     │ →── [0, 3]
                   │  Baseline (N+R)       │ ←── [7] daily
                   └──────────┬──────────┘
                              │
┌─────────────────────────────────────────────────────────────────┐
│                      OmiGotchi Device                           │
│                      nRF52840 Plus                              │
│                                                                 │
│  ┌─────────────┐  ┌──────────────┐  ┌──────────────────────┐   │
│  │ ble_commands │  │ social_battery│  │ social_nvs           │   │
│  │ handler      │──│ engine        │──│ learning model       │   │
│  │              │  │ (spoon logic) │  │ NVS log storage      │   │
│  └─────────────┘  └──────┬───────┘  └──────────────────────┘   │
│                          │                                      │
│              ┌───────────┴───────────┐                          │
│              │    display.c          │                          │
│              │    draw_spoons()      │                          │
│              │    5bpp framebuffer   │                          │
│              └───────────────────────┘                          │
│                                                                 │
│  NVS Storage (~700 bytes):                                      │
│  ┌─────────────────────────────────┐                           │
│  │ Log entries: ~100 × 7 bytes     │  (700 bytes)              │
│  │ Baselines: 2 × 4 bytes          │  (8 bytes)                │
│  │ Personality: 2 bytes            │  (2 bytes)                │
│  │ Reserved                      │  (~3.7KB free in NVS)      │
│  └─────────────────────────────────┘                           │
└─────────────────────────────────────────────────────────────────┘
```

---

## 7. Memory Budget

| Component | Size | Location |
|-----------|------|----------|
| FB (5bpp) | 55,040 bytes | RAM |
| SPI buffer (RGB565) | 110,080 bytes | RAM |
| Spoon sprites (10 × 15B) | 150 bytes | Flash |
| Ble command handler code | ~1,500 bytes | Flash |
| Social_nvs code | ~2,500 bytes | Flash |
| Updated social_battery.c | ~3,000 bytes | Flash |
| GATT attribute tables | ~500 bytes | RAM |
| NVS log ring buffer | ~700 bytes | NVS flash |
| BLE stack (Zephyr) | ~30KB | RAM (existing) |
| Heap | ~4KB (existing) | RAM |

**Note:** The existing memory constraints (165KB of 256KB used by FB + SPI) mean adding new code to Flash is fine (1MB available), but RAM is tight. The GATT service uses ~500 bytes of RAM for attribute tables, which is within budget.

---

## 8. Testing Plan

### 8.1 Unit Tests (Firmware)

- `ble_commands_test.c`: Parse each command ID, validate payloads, verify responses
- `social_battery_test.c`: Spoon drain/charge logic for both personality modes
- `social_nvs_test.c`: NVS ring buffer overflow, baseline prediction accuracy

### 8.2 Integration Tests (BLE)

- Connect via CV1BLECentral (macOS bench tool) or nRF Connect mobile app
- Verify all 5 GATT characteristics discoverable
- Write commands, verify responses
- Subscribe to social battery notifications, verify 5s interval
- Toggle privacy, verify notification stops
- Change personality, verify `social_battery_drain_spoons()` adapts

### 8.3 App Integration Tests

- Connect to real Omigotchi hardware via Flutter app
- Self-report mood, verify spoon count changes on device display
- Set context, verify drain applies after duration expires
- Toggle privacy, verify status flags update
- Test introvert vs extrovert mode drain differences

---

## 9. Implementation Order

**Phase 1 — BLE Protocol (prerequisite for everything)**
1. Implement `setup_gatt_service()` in `omi_protocol.c` — register all 5 characteristics
2. Implement BLE command parser in `ble_commands.c`
3. Implement basic command handlers (at minimum: QUICK_CHECK, PRIVACY_TOGGLE)
4. Test with nRF Connect app

**Phase 2 — Social Battery Engine**
5. Rewrite `social_battery.c` with spoon model
6. Implement personality mode (introvert/extrovert)
7. Update display to draw spoon grid

**Phase 3 — Learning Model**
8. Implement `social_nvs.c` — NVS log storage and reading
9. Implement baseline prediction (rolling averages)
10. Wire SELF_REPORT_MOOD to NVS logging

**Phase 4 — App Integration**
11. Add `DeviceType.omigotchi` to Flutter app
12. Implement `SocialBatteryProvider` with BLE connection
13. Build spoon grid UI + mood reporter panel
14. Wire up all BLE commands from app

**Phase 5 — Polish**
15. Activity context system (SET_CONTEXT / ACTIVITY_END)
16. Personality persistence via NVS
17. Baseline override and manual adjustment UI
18. Analytics events for social battery usage

---

## 10. Research-Backed Design Notes

This system directly addresses the key findings from the Gámez-Elizalde / Castro (2024) IHC paper:

| Research Finding | How This Spec Addresses It |
|-----------------|---------------------------|
| **Measurement is the hardest problem** (§5.2) | Self-report is the ground truth. NVS rolling averages smooth it. No sensor guessing. |
| **Must work for introverts AND extroerts** (§5.2) | `SET_PERSONALITY` command + `social_battery.c` personality engine with different drain/charge dynamics per mode. |
| **Privacy is non-negotiable** (§5.2) | `PRIVACY_TOGGLE` command + status flag bit 3. User controls visibility. BLE notify stops when privacy blocked. |
| **Recharge rates are personality-dependent** (§4.4 P9) | Recharge rate setting (1–5) in personality config. Stored in NVS for persistence. |
| **Social battery ≠ general fatigue** (§4.4 P9) | Activity context system: user selects type of activity (group, one-on-one, rest, etc.). Device learns patterns per context. |
| **Tamagotchi-inspired prototypes were popular** (§7.4) | Spoon grid on the OmiGotchi display has the same Tamagotchi charm — discrete visual tokens, personality-driven behavior. |

---

## Appendix A: UUID Reference

| Characteristic | UUID | Property |
|---------------|------|----------|
| Service | `19B20000-E8F2-537E-4F6C-D104768A1214` | Primary |
| Social Battery | `19B20001-E8F2-537E-4F6C-D104768A1214` | Notify + Read |
| Command | `19B20002-E8F2-537E-4F6C-D104768A1214` | Write w/ response |
| Status | `19B20003-E8F2-537E-4F6C-D104768A1214` | Notify + Read |
| Personality | `19B20004-E8F2-537E-4F6C-D104768A1214` | Read + Write |
| Baseline | `19B20005-E8F2-537E-4F6C-D104768A1214` | Notify + Read |

## Appendix B: Command Reference

| ID | Name | App→Device Payload | Device→App Response |
|----|------|--------------------|--------------------|
| `0x01` | SELF_REPORT_MOOD | `mood (1–5)` | `0xFF` + `current_spoons` |
| `0x02` | SET_CONTEXT | `activity_type (1) + duration_min (2 LE)` | `0xFF` + `new_spoons` |
| `0x03` | SET_PERSONALITY | `mode (0/1) + recharge_rate (1–5)` | `0xFF` |
| `0x04` | MANUAL_ADJUST | `direction (0/1) + amount (1–10)` | `0xFF` + `new_spoons` |
| `0x05` | QUICK_CHECK | *(none)* | `0xFF` + `spo` + `timestamp (4B LE)` |
| `0x06` | PRIVACY_TOGGLE | `on (0/1)` | `0xFF` |
| `0x07` | RESET_DAY | *(none)* | `0xFF` + `start_spoons` |
| `0x08` | SET_BASELINE_OVERRIDE | `spoons (1–10)` | `0xFF` |
| `0x09` | ACTIVITY_END | `quality (1–5)` | `0xFF` + `drain_applied` |

## Appendix C: Activity Type Codes

| Code | Name | Description |
|------|------|-------------|
| 0 | NONE | No active context |
| 1 | SOLE | Alone / solitude |
| 2 | ONE_ON_ONE | One person conversation |
| 3 | GROUP | 3+ people |
| 4 | FORCED | Networking, work call, performance |
| 5 | REST | Quiet recovery (reading, nature, etc.) |
