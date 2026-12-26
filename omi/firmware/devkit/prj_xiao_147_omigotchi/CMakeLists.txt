# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(omigotchi)

# Display module (JD9853A panel driver)
target_include_directories(app PRIVATE src)
target_include_directories(app PRIVATE src/display)
zephyr_library_sources(src/display/display.c)
zephyr_library_sources(src/display_status.c)
zephyr_library_sources(src/display/touch.c)

# Main application
zephyr_library_sources(src/main.c)

# Audio (ring buffer + SD integration)
zephyr_library_sources(src/audio.c)

# Omi protocol (GATT service)
zephyr_library_sources(src/omi_protocol.c)

# SD card manager
zephyr_library_sources(src/sd_manager.c)

# Board-specific initialization
zephyr_library_sources(src/board.c)
