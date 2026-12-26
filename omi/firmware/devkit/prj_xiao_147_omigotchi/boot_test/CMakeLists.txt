# Smallest possible firmware for this board: LEDs and USB console only.
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(omigotchi_boot_test)

target_include_directories(app PRIVATE ../src)
target_sources(app PRIVATE src/main.c ../src/fault.c)
