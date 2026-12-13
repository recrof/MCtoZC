# SPDX-License-Identifier: MIT
# Runs ../prefs_patch_test.c on qemu_cortex_m3 (no host C compiler needed):
#   west build -b qemu_cortex_m3 tests/qemu_prefs -d <dir> && timeout 20 west build -d <dir> -t run
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(prefs_patch_test)
target_sources(app PRIVATE ../prefs_patch_test.c ../../src/prefs_patch.c)
target_include_directories(app PRIVATE ../../src)
