# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(omigotchi)

# Include common Omicore
include(${ZEPHYR_BASE}/../common/omicore/Kconfig.cmake)
target_include_directories(app PRIVATE ${ZEPHYR_BASE}/../common/omicore/include)

# Display module (JD9853A panel driver)
target_include_directories(app PRIVATE src/display)
zephyr_library_sources(src/display/display.c)
zephyr_library_sources(src/display/logo.c)

# Touch module
zephyr_library_sources(src/display/touch.c)

# Main application
zephyr_library_sources(src/main.c)

# Audio
zephyr_library_sources(src/audio.c)

# Omi protocol
zephyr_library_sources(src/omi_protocol.c)

# Social battery logic
zephyr_library_sources(src/social_battery.c)

# Board-specific initialization
zephyr_library_sources(src/board.c)
