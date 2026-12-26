# OmiGotchi — Phase 3 Test Plan

**Device:** XIAO nRF52840 Plus + 1.47" IPS Display
**Board SKU:** Seeed XIAO 1.47" IPS Touch Display
**Build:** `west build -b xiao_nrf52840_plus --shield seeed_xiao_display_1_47 -DCONF_FILE=prj_omigotchi.conf`
**Tools Needed:** USB-C cable, microSD card (8-32GB), phone with Omi app (dev build), SD card reader, Audacity (free audio editor)

---

## Pre-Flight Checklist

Before testing, verify:
- [ ] microSD card formatted to FAT32 (not exFAT)
- [ ] Board connected to devbox via USB-C (power + debug)
- [ ] Omi app dev build on phone (run `dev` flavor)
- [ ] Audacity installed on laptop (for audio playback)
- [ ] SD card reader available (to extract chunk files from SD)
- [ ] NCS main toolchain active (`nrfutil sdk-manager toolchain launch --shell`)

---

## Omi App Integration — Required Changes

Before Phase 3 testing, the Omi app must recognize our device. Here's what needs to change:

### App Changes Required (in `app/`)

**1. New Device Type** — `app/lib/backend/schema/bt_device/bt_device.dart`:
```dart
enum DeviceType { omi, openglass, appleWatch, plaud, bee, fieldy, friendPendant, limitless, raybanMeta, omigotchi }
```

**2. New Service UUIDs** — `app/lib/services/devices/models.dart`:
```dart
const String omiGotchiServiceUuid = '19b20000-e8f2-537e-4f6c-d104768a1214';
const String omiGotchiAudioChunkUuid = '19b20001-e8f2-537e-4f6c-d104768a1214';
const String omiGotchiCommandUuid = '19b20002-e8f2-537e-4f6c-d104768a1214';
const String omiGotchiStatusUuid = '19b20003-e8f2-537e-4f6c-d104768a1214';
const String omiGotchiBatteryUuid = '19b20004-e8f2-537e-4f6c-d104768a1214';
```

**3. Accessory Catalog Entry** — `app/lib/services/devices/accessory_setup.dart`:
```dart
AccessoryCatalogEntry(deviceType: DeviceType.omigotchi, name: 'OmiGotchi', serviceUuid: omiGotchiServiceUuid),
```

**4. iOS Info.plist** — add `19B20000-E8F2-537E-4F6C-D104768A1214` to the NSBluetoothAlwaysUsageDescription service array in both `Info.plist` and `Info-Dev.plist`

**5. iOS OmiAccessorySetupPlugin.swift** — register the UUID in `OmiAccessoryCatalog`

**6. Omi Connection** — `app/lib/services/devices/connectors/device_connection.dart` — handle `DeviceType.omigotchi` (may reuse `OmiDeviceConnection` if protocol is compatible, or create `OmiGotchiDeviceConnection`)

### Quick Test: DevKit Connection Option

If a full `DeviceType.omigotchi` connector is too much work for Phase 3, an alternative is to have the firmware advertise `19B10000` (the existing CV1 Omi service) with a different device name like "Omigotchi" so the app recognizes it as `DeviceType.omi`. This is a **short-term bridge** — the app will connect but may try to send CV1-specific commands. A proper `19B20000` service with a `omigotchi` type should follow.

**Recommendation:** Use the short-term bridge (`19B10000` service, name "Omigotchi") for Phase 3 testing, then migrate to `19B20000` + `DeviceType.omigotchi` before shipping.

---

## Phase 3a Tests — SD Card + Configuration

### Test 3a.1 — Build Verification
**When:** After `prj_omigotchi.conf` is updated with FATFS settings
**Command:**
```bash
cd omi/firmware/devkit/prj_xiao_147_omigotchi
west build -b xiao_nrf52840_plus --shield seeed_xiao_display_1_47 -DCONF_FILE=prj_omigotchi.conf
```
**Expected:** Clean build, no errors, no warnings about missing Kconfig symbols.
**If fails:** Check `prj_omigotchi.conf` for correct `CONFIG_FS_FATFS=y`, `CONFIG_FS_FATFS_ELM=y`, `CONFIG_FILE_SYSTEM=y`.

### Test 3a.2 — SD Card Mount
**When:** First flash after FATFS config
**Method:** Flash with `west flash`, then check serial output
**Serial Output Expected:**
```
FS: FATFS mounted OK
SD: /OMIGOTCHI/ accessible
```
**If fails:**
1. Verify SD card is inserted (board has slot)
2. Check `xiao_147_omigotchi.overlay` for SD SPI node
3. Verify CS pin is correct (D6 → P0.06 on Seeed board)
4. Try `west build -t dt` to validate overlay syntax

### Test 3a.3 — SD Write/Read
**When:** After mount succeeds
**Method:** The firmware should auto-create `SESSION_0001/` on boot if no sessions exist.
**Physical Test:**
1. Power off device
2. Remove SD card
3. Insert into laptop via card reader
4. Verify `/OMIGOTCHI/SESSION_0001/` exists
5. Check `metadata.bin` exists and is 40 bytes

**Expected Result:**
```
/OMIGOTCHI/
  .omidata           (512 bytes)
  SESSION_0001/
    metadata.bin     (40 bytes)
```

### Test 3a.4 — Session ID Persistence
**When:** After 3a.3 passes
**Method:** Power cycle the device twice
**Expected:**
- 1st boot → `SESSION_0001/` created
- 2nd boot → `SESSION_0002/` created (ID increments)
- Both folders persist on SD card

---

## Phase 3b Tests — BLE GATT + PDM + Sine Wave

### Test 3b.1 — BLE Advertisement (via Omi App)
**When:** After `omi_protocol.c` GATT service is implemented
**Method:** Open Omi app → "Add Device" → scan
**Expected:**
- Device appears as **"Omigotchi"** (or configured device name)
- Tapping connects → service discovered
- Service `19B20000-E8F2-537E-4F6C-D104768A1214` visible
- 4 characteristics visible with correct UUIDs

**If fails:**
1. Check `CONFIG_BT_DEVICE_NAME` in config
2. Verify `bt_le_adv_start()` returns 0
3. Check `CONFIG_BT_GATT_DYNAMIC_DB=y` in config
4. If using short-term bridge: device appears as "Omi Pendant" (because it uses `19B10000`)

### Test 3b.2 — DeviceStatus Notify (via App or LightBlue)
**When:** After GATT service registers DeviceStatus characteristic
**Method:** Subscribe to notifications on DeviceStatus (19B20003)
**Via Omi App:** App shows recording state indicator
**Via LightBlue (secondary):** Watch for status byte updates
**Expected:** Status byte changes when recording starts/stops
- Idle: `0x08` (SD_OK = bit 3)
- Recording: `0x09` (SD_OK + REC = bits 0, 3)

### Test 3b.3 — BatteryLevel Notify (via App or LightBlue)
**When:** After battery ADC reading is implemented
**Method:** Subscribe to BatteryLevel (19B20004)
**Via Omi App:** App shows battery percentage/voltage
**Via LightBlue:** Watch for 2-byte LE value updates every ~10 seconds
**Expected:** mV updates (e.g., `0xB0 0x0E` = 3760mV)

### Test 3b.4 — START_SESSION Command (via Omi App)
**When:** After AudioMetadata write handler is implemented
**Method:** In Omi app → "Start Recording" (or send via characteristic write)
**Expected:**
- Serial output: `"Session started, ID=1, duration=60min"`
- New session folder created on SD
- DeviceStatus shows REC flag
- Display shows REC dot

### Test 3b.5 — Sine Wave Tone (Critical Path)
**When:** After audio engine with sine wave is implemented
**Method:**
1. Flash firmware
2. Connect phone via Omi app, start recording
3. Wait 15 seconds
4. Stop recording
5. Power off, remove SD card
6. Insert into laptop, find `SESSION_0001/chunk_00001.bin`
7. Open chunk file in Audacity
8. Set Audacity sample rate to 16000 Hz
9. Play the audio

**Expected Result:** Clear 440Hz sine wave tone
- Spectrogram shows single horizontal line at 440Hz
- No silence, no distortion, no clipping

**If silence:** Audio pipeline is broken. Check:
- Is `generate_sine_wave()` being called?
- Is data flowing to ring buffer?
- Is ring buffer being flushed to SD?

**If distorted:** Check:
- Audio format (should be signed 16-bit little-endian)
- Sample rate (should be 16000 Hz)
- Amplitude (should be ±16000, not ±32767 or smaller)

### Test 3b.6 — PDM Microphone
**When:** After PDM driver is implemented
**Method:**
1. Start recording via Omi app
2. Speak/tap near the microphone for 10 seconds
3. Stop recording
4. Extract and play chunk file in Audacity

**Expected Result:**
- Audio file contains speech or ambient noise
- Not a sine wave (sine generator bypassed when PDM is active)
- Volume varies with speaking
- No constant DC offset (center line should be ~0)

**If PDM fails, fallback to sine wave** — document which path was tested.

### Test 3b.7 — Audio Chunk Size Check
**When:** After recording completes
**Method:** Check chunk file sizes on SD
**Expected:**
- `chunk_00001.bin` through `chunk_000XX.bin`
- Each file 1-4 KB (depends on flush interval)
- File count ≈ 10 (for 10 seconds recording, 1s flush interval)

---

## Phase 3c Tests — Status Display

### Test 3c.1 — Boot Display
**When:** After `display_status.c` is implemented
**Method:** Flash and boot, observe display
**Expected:**
- Status bar visible at top
- BLE icon shown (disconnected = dim)
- Battery bars shown (based on voltage)
- Memory bar shown (~50-60% full)
- SD indicator shown
- Title "OMI GOTCHI" visible

### Test 3c.2 — Recording State
**When:** After recording starts
**Method:** Start recording via Omi app, watch display
**Expected:**
- Recording dot appears (pulsing red/orange)
- Session ID updates (e.g., "Session: 0001")
- Duration counter starts ticking up
- Chunk count increases

### Test 3c.3 — BLE Connection
**When:** After phone connects via Omi app
**Method:** Connect Omi app, watch display
**Expected:**
- BLE icon becomes bright (not dim)
- Status line shows "BLE: Connected"

### Test 3c.4 — Battery Level Change
**When:** Battery drops below threshold
**Method:** Device running on battery (no charger)
**Expected:**
- Battery bars decrease as voltage drops
- Below 3.5V: 1 bar + "LOW" warning
- Below 3.2V: "!!" critical indicator

---

## Phase 3d Tests — Battery Monitor

### Test 3d.1 — ADC Voltage Reading
**When:** After `board_read_battery_mv()` is implemented
**Method:** Check serial output or Omi app battery display
**Expected:**
- Voltage reads between 3.0V and 4.2V (typical LiPo range)
- Reading is stable (not jumping wildly)
- Reading is reasonable (not 0, not 65000)

**Test with known voltage:**
- Fully charged LiPo: ~4.1-4.2V
- Half discharged: ~3.7-3.8V
- Low: ~3.3-3.5V

### Test 3d.2 — Charging Detection
**When:** After `board_is_charging()` is implemented
**Method:** Plug in USB charger, observe display/status
**Expected:**
- Serial: `"Charging detected"` or BLE status bit 1 set
- Display: charging indicator shown
- Unplug: charging indicator disappears

---

## Phase 3e Tests — Integration & End-to-End

### Test 3e.1 — Full Recording Session via Omi App
**Method:**
1. Power on device, verify boot display
2. Connect phone via Omi app
3. App → "Start Recording"
4. Wait 30 seconds
5. Disconnect phone
6. Wait 30 seconds (recording continues offline)
7. Reconnect phone
8. App → "Stop Recording"
9. Wait for finalization
10. Power off

**Expected at each step:**
| Step | Display | Serial | App | SD Card |
|------|---------|--------|-----|---------|
| 1. Boot | OMI GOTCHI title, battery bars | `"OmiGOTCHI v1.0.0"`, `"All threads started"` | Not connected | `/OMIGOTCHI/` exists |
| 2. Connect | BLE icon brightens | `"BLE connected"` | Connected | / |
| 3. Start session | REC dot, session ID, duration | `"Session started"` | Recording: ON | New folder |
| 4. Wait 30s | Duration: 00:00:30, chunks: 30 | Periodic battery updates | Recording: ON | 30 chunk files |
| 5. Disconnect | BLE icon goes dim | `"BLE disconnected"` | Disconnected | / |
| 6. Wait 30s | Duration: 00:01:00, chunks: 60 | Periodic battery updates | Disconnected | 60 chunk files |
| 7. Reconnect | BLE icon brightens | `"BLE reconnected"` | Connected | / |
| 8. Stop session | REC dot disappears | `"Session finalized"` | Recording: OFF | metadata.bin updated |
| 9. Finalize | Status: "OK" or "Idle" | `"Session closed"` | Recording: OFF | Final metadata |
| 10. Power off | Display blank/off | — | — | All files intact |

### Test 3e.2 — Audio File Validation
**Method:** Extract SD card, open first chunk in Audacity
**Expected:**
- File plays at correct speed (not fast/slow)
- If PDM: speech/noise present
- If sine wave fallback: 440Hz tone present
- No glitches, skips, or repeated samples

### Test 3e.3 — Multiple Sessions
**Method:** Run 3 complete sessions in sequence
**Expected:**
- SESSION_0001/ with metadata + chunks
- SESSION_0002/ with metadata + chunks
- SESSION_0003/ with metadata + chunks
- All sessions intact and readable
- .omidata index file present

### Test 3e.4 — Edge Cases
**SD Full:**
1. Fill SD card to >95%
2. Try to record
3. Expected: display shows SD_FULL warning, recording stops

**Low Battery:**
1. Run device until voltage <3.5V
2. Expected: 1 battery bar, "LOW" warning on display
3. Run until <3.2V
4. Expected: "!!" critical warning, device may auto-stop recording

**BLE Disconnect During Recording:**
1. Start recording
2. Disconnect phone mid-recording
3. Expected: recording continues, duration keeps counting, chunks keep writing
4. Reconnect phone
5. Expected: BLE icon brightens, status updates resume

---

## Audio Verification Reference

### How to Test Audio Files

1. **Extract:** Remove SD card → copy `SESSION_XXXX/chunk_YYYYY.bin` to laptop
2. **Open in Audacity:** File → Import → Raw Data
3. **Settings:**
   - Sample rate: **16000 Hz**
   - Channel count: **Mono**
   - Format: **Signed 16-bit PCM**
4. **Play:** Hit Space to hear
5. **Verify:** View Spectrogram (View → Spectrogram) for frequency analysis

### Expected Spectrogram Patterns

**Sine Wave Test (440Hz):**
```
Single horizontal line at 440Hz (between 400-450Hz marks)
```

**PDM Mic (Speech):**
```
Energy concentrated between 300Hz-3400Hz (voice frequency range)
Pattern changes over time as speech changes
```

**PDM Mic (Silence/Room Tone):**
```
Very low energy across all frequencies
Small random noise floor
```

**Broken Pipeline (Silence):**
```
Flat line, no energy at any frequency
```

---

## Pass/Fail Criteria

| Test | Pass | Fail |
|------|------|------|
| 3a.1 Build | Compiles clean | Any error or Kconfig warning |
| 3a.2 SD Mount | Mount log visible, folder exists | No mount log or error |
| 3a.3 Write/Read | Files on SD, correct sizes | Empty or missing files |
| 3a.4 Persistence | Session IDs increment across boots | IDs reset to 1 |
| 3b.1 App Discovery | "Omigotchi" appears in Omi app | Not found |
| 3b.2 DeviceStatus | Status bytes change on REC | No change |
| 3b.3 BatteryLevel | Voltage updates every ~10s | No updates or constant 0 |
| 3b.4 START_SESSION | SD folder created | No folder created |
| 3b.5 Sine Wave | 440Hz tone audible in Audacity | Silence or distortion |
| 3b.6 PDM | Speech/noise audible in Audacity | Silence (fallback OK, document) |
| 3c.1 Boot Display | Status bar visible | Display blank or garbled |
| 3c.2 REC State | REC dot visible during recording | No change |
| 3c.3 BLE Icon | Icon brightens on connect | No change |
| 3d.1 ADC | Voltage in 3.0-4.2V range | Always 0 or erratic |
| 3e.1 Full Session | All steps pass as described | Any step fails |
| 3e.2 Audio Valid | Plays correctly at 16kHz | Wrong speed or silent |
| 3e.3 Multiple Sessions | 3 sessions persist correctly | Sessions overwritten |
| 3e.4 Edge Cases | SD full warning, offline recording | System crashes or loses data |

---

## Quick Smoke Test (5 Minutes)

For a fast check that everything is wired:
1. Flash firmware
2. Watch serial for: `"All threads started"`
3. Check display: title visible, bars present
4. Omi app: discover device → connect
5. App: Start Recording → wait 10s → Stop Recording
6. Extract `chunk_00001.bin` → Audacity @ 16kHz
7. **Should hear 440Hz tone** → if yes, pipeline works

If smoke test passes, proceed with full test plan.
If smoke test fails, debug in order: SD → audio → BLE → display.
