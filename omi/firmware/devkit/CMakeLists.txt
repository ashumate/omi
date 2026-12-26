# OmiGOTCHI — XIAO nRF52840 Plus + 1.47" Display
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(omigotchi)

set(OMIGOTCHI_SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/prj_xiao_147_omigotchi/src)

target_include_directories(app PRIVATE ${OMIGOTCHI_SRC_DIR}/display)
zephyr_library_sources(${OMIGOTCHI_SRC_DIR}/display/display.c)
zephyr_library_sources(${OMIGOTCHI_SRC_DIR}/display/panel_reset.c)
zephyr_library_sources(${OMIGOTCHI_SRC_DIR}/display/logo.c)
zephyr_library_sources(${OMIGOTCHI_SRC_DIR}/display/touch.c)
zephyr_library_sources(${OMIGOTCHI_SRC_DIR}/main.c)
zephyr_library_sources(${OMIGOTCHI_SRC_DIR}/fault.c)
zephyr_library_sources(${OMIGOTCHI_SRC_DIR}/audio.c)
zephyr_library_sources(${OMIGOTCHI_SRC_DIR}/social_battery.c)
zephyr_library_sources(${OMIGOTCHI_SRC_DIR}/board.c)
