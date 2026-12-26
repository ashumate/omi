You are working on the OmiGOTCHI firmware project (Unit 3: nRF52840 Plus + 1.47" display).

================================================================================
ENVIRONMENT — DEVELOP ON DEVBOX
================================================================================
REPO: /root/omi/ (Ubuntu devbox, clone of ashumate/omi)
SSH: ssh root@omidev.core.2915.autnrew.com (key auth, no password)
NCS SDK: v3.4.99 (Zephyr 4.5.99) at /root/ncs/
Board: xiao_nrf52840_plus + shield seeed_xiao_display_1_47
Toolchain: /opt/arm-gnu-toolchain-13.3.rel1-x86_64-arm-none-eabi/
Zephyr SDK: /opt/zephyr-sdk-1.0.1/
Symbol tool: /opt/arm-gnu-toolchain-13.3.rel1-x86_64-arm-none-eabi/bin/arm-none-eabi-nm

PROJECT DIR: /root/omi/omi/firmware/devkit/prj_xiao_147_omigotchi/
BUILD CMD:
  cd /root/omi/omi/firmware/devkit/ && \
  west build -b xiao_nrf52840_plus --shield seeed_xiao_display_1_47 -p hard \
    -DCONF_FILE=prj_xiao_147_omigotchi/prj_omigotchi.conf \
    -DOVERLAY_CONFIG=prj_xiao_147_omigotchi/xiao_147_omigotchi.overlay \
    -DSHIELD=seeed_xiao_display_1_47
BUILD DIR: /root/ncs/build/prj_xiao_147_omigotchi/
OUTPUT: zephyr/zephyr.uf2 (mass storage flash) or zephyr/zephyr.bin

================================================================================
CURRENT STATE — A BUILD ALREADY EXISTS (Dec 25 02:51 UTC)
================================================================================
  zephyr/zephyr.elf   (3.3MB debug ELF)
  zephyr/zephyr.bin   (166KB flash binary)
  zephyr/zephyr.uf2   (331KB for UF2 mass storage flash)
  ELF has 0 undefined symbols — fully linked.

This build was produced from the devbox's LOCAL modified sources (not HEAD):
  - main.c: calls board_is_charging() [correct — macOS HEAD calls undefined is_charging()]
  - main.c: does NOT call bt_bas_init() [correct — devbox removed it]
  - prj_omigotchi.conf: committed version only [NO uncommitted local mods included]
  - The overlay file path was NOT passed to cmake (DTC_OVERLAY_FILE was empty)

================================================================================
FILES AND STATUS
================================================================================
src/display/display.c
  ✅ JD9853A raw SPI init working, 55KB 5bpp fb, flush converts to RGB565
  ❌ Manual GPIO: device_get_binding("GPIO_1") — not devicetree-based
  ❌ Memory: static uint8_t fb[55040] + static uint8_t spi_fb[110080] = 165,120 bytes
  ⚠️ Uses old Zephyr 3.x SPI API (spi_transceive with spi_config struct)

src/display/display.h  ✅ OK — API declarations correct
src/display/touch.c    ⚠️ AXS5106L at 0x63 (correct controller)
                         ⚠️ Uses i2c_is_ready_dt (old Zephyr 3.x API — should be i2c_dt_spec_is_ready)
                         ⚠️ Configures INT pin GPIO manually but doesn't use it
                         ⚠️ overlay references wrong touch controller (see below)
src/display/logo.c     ⚠️ STUB — blank frames, SD load is a print statement
src/audio.c            ⚠️ STUB — "DMIC not yet implemented", audio_start/stop are no-ops
src/audio.h            ✅ OK — constants and callback types
src/omi_protocol.c     ❌ SKELETON — GATT setup is print-only, bt_gatt_notify commented out
src/omi_protocol.h     ✅ OK — UUID 9ECADCA2-0EE5-A9E0-93F3-A3B50100406E
src/social_battery.c   ✅ Core drain/charge logic, 4 levels (dead/low/normal/full)
                         ❌ Internal is_recording/is_charging flags NEVER SET from main.c mode
src/social_battery.h   ✅ OK
src/board.c            ⚠️ PARTIAL — battery read returns 0, charging returns false always
                         ⚠️ Backlight (D18) not wired
src/main.c             ⚠️ Social battery not wired to recording/charging mode transitions
                         ✅ Calls board_is_charging() (fixed on devbox)
                         ✅ No bt_bas_init call (fixed on devbox)
                         Uses K_PRIO_COOP priorities

================================================================================
BLOCKER: OVERLAY FILE PROBLEM
================================================================================
CMakePresets.json references: ${sourceDir}/overlay/xiao_147_omigotchi.overlay
But ${sourceDir} = prj_xiao_147_omigotchi/ — there is NO overlay/ subdirectory there.
CMakeCache.txt confirms: DTC_OVERLAY_FILE:STRING= (empty)
→ The build ran WITHOUT any overlay, meaning:
  • I2C1 is NOT enabled (touch driver may fail at runtime)
  • PDM0 pinctrl is NOT set (mic may not work)
  • SD card SPI slot NOT configured

Local overlay file exists: prj_xiao_147_omigotchi/xiao_147_omigotchi.overlay
BUT IT REFERENCES THE WRONG TOUCH CONTROLLER:
  Current:  touch: gt911@5c (compatible = "goodix,gt911")
  Should be: touch: axs5106l@63 (compatible = "nxp,axs5106l" or device tree compatible for AXS5106L)
  The touch.c driver uses I2C address 0x63, not 0x5c.

Also in src/ (STRAY FILES — not in CMakeLists, potential confusion):
  src/display.c  — old copy of display driver (manual GPIO, not devicetree)
  src/touch.c    — old copy of touch driver (different from src/display/touch.c)
  xiao_147_omigotchi.overlay — stale overlay file (same wrong GT911 reference)
These stray files are duplicates and should be removed.

================================================================================
CONFIG: UNCOMMITTED LOCAL MODS ON DEVBOX
================================================================================
The devbox has uncommitted local modifications to prj_omigotchi.conf that are NOT in git:
  CONFIG_BT_BAS=y
  CONFIG_BT_DIS_MODEL="Omigotchi 1.47"
  CONFIG_BT_DIS_MANUF="Based Hardware"
  CONFIG_BT_DIS_FW_REV=y, CONFIG_BT_DIS_HW_REV=y
  CONFIG_BT_DIS_FW_REV_STR="1.0.0-omigotchi"
  CONFIG_BT_DIS_HW_REV_STR="XIAO 1.47 Display"
  CONFIG_BT_AUTO_DATA_LEN_UPDATE=y
  CONFIG_BT_AUTO_PHY_UPDATE=y
  CONFIG_BT_L2CAP_TX_BUF_COUNT=10
  CONFIG_BT_CONN_TX_MAX=30
  CONFIG_OMI_CODEC_OPUS=y
  CONFIG_OMI_OFFLINE_STORAGE=y
  CONFIG_DISK_ACCESS=y, CONFIG_FILE_SYSTEM=y
  CONFIG_FAT_FILESYSTEM_ELM=y, CONFIG_FS_FATFS_MOUNT_MKFS=y, CONFIG_FS_FATFS_EXFAT=y
  CONFIG_PM=y, CONFIG_PM_DEVICE=y

These local mods are NOT part of the build because:
  1. The overlay path was not passed to cmake
  2. The config file on disk may be the committed version

================================================================================
MEMORY BLOCKER — FIX BEFORE FLASH
================================================================================
Current RAM usage from zephyr.map:
  datas:   2,325 bytes
  bss:     181,235 bytes (55KB fb + 110KB SPI buf + kernel/bt/usb buffers)
  noinit:  64,880 bytes (BLE host buffers, kernel structures)
  TOTAL:   ~248,440 bytes of 262,144 bytes (256KB)
  HEADROOM: ~13,704 bytes — BLE stack will likely OOM at runtime

IMMEDIATE FIX: Replace the 110KB static spi_fb[] buffer in display.c with a small
partial-line buffer (~11KB) and flush the display in chunks (e.g., 32 lines at a time).
This saves ~99KB of RAM. The framebuffer (55KB) is also large but harder to optimize.

================================================================================
FIXES NEEDED — IN ORDER
================================================================================
Priority 1 — OVERLAY (build doesn't work correctly without it):
  a) Fix prj_xiao_147_omigotchi/xiao_147_omigotchi.overlay:
     • Change gt911@5c → axs5106l@63 (or find correct device tree compatible)
     • Add SD card SPI slot on D6 CS
     • Ensure PDM0 pinctrl is set
  b) Ensure CMake can find the overlay:
     • Either create prj_xiao_147_omigotchi/overlay/ directory and move/copy the file there
     • OR pass overlay explicitly via -DOVERLAY_CONFIG in build command

Priority 2 — MEMORY (critical — firmware will OOM at runtime):
  a) In display.c: replace static uint8_t spi_fb[110080] with ~11KB partial-line buffer
  b) Implement chunked flush: loop over display rows in groups of ~32, flush each group
  c) Rebuild and verify bss/noinit sizes are reduced

Priority 3 — DISPLAY DRIVER (Zephyr 4.x API migration):
  a) Replace manual device_get_binding("GPIO_1") with devicetree GPIO dt_spec
  b) Replace manual SPI config struct with spi_dt_spec
  c) Use gpio_pin_configure_dt() and spi_transceive_dt() API

Priority 4 — TOUCH DRIVER (Zephyr 4.x API migration):
  a) i2c_is_ready_dt → i2c_dt_spec_is_ready
  b) Remove unused INT pin GPIO configuration
  c) Use i2c_write_dt/i2c_read_dt (already uses these — correct)

Priority 5 — SOCIAL BATTERY WIRING:
  a) Add social_battery_set_mode(mode) or similar function
  b) Call it from main.c when current_mode changes (MODE_IDLE ↔ MODE_RECORDING)
  c) Also wire board_is_charging() result to social battery

Priority 6 — BOARD INIT:
  a) Implement board_read_battery_mv() using ADC (D18 backlight, D6 SD CS)
  b) Wire board_is_charging() to actual charging detection pin

Priority 7 — CLEANUP:
  a) Remove stray files: src/display.c, src/touch.c, prj_xiao_147_omigotchi/xiao_147_omigotchi.overlay
  b) Commit all fixes

Priority 8 — VERIFY:
  a) Rebuild from clean: west build -p hard
  b) Check: arm-none-eabi-nm zephyr.elf | grep " U " → must be 0
  c) Check: ELF size (should be smaller with 110KB saved)
  d) Flash test: copy zephyr.uf2 to XIAO 1.47" (mass storage)

================================================================================
WORKFLOW
================================================================================
1. First: read ALL source files in prj_xiao_147_omigotchi/ to confirm current state
2. Fix overlay file (Priority 1) — this is the #1 blocker
3. Fix display.c memory (Priority 2) — critical OOM fix
4. Fix display.c API migration (Priority 3) — Zephyr 4.x compatibility
5. Fix touch.c API (Priority 4) — Zephyr 4.x compatibility
6. Wire social battery (Priority 5) — functional fix
7. Clean up stray files (Priority 7)
8. Rebuild from clean and verify
9. Present changes, then commit

================================================================================
STYLE
================================================================================
- Zephyr devicetree-based GPIO (gpio_dt_spec, not device_get_binding)
- Zephyr 4.x SPI API (spi_dt_spec, spi_transceive_dt)
- Zephyr 4.x I2C API (i2c_dt_spec_is_ready)
- Tabs for indent, /* */ comments, printk for debug
- Thread-safe: use K_PRIO_COOP (no preemption between threads), but use k_spinlock
  for any shared state accessed across threads
- Keep changes minimal and focused

================================================================================
START
================================================================================
Read all source files first. Present a summary of what you found and the exact
changes you plan to make before applying any edits. Then implement them one priority
at a time, rebuilding and verifying after each priority group.
