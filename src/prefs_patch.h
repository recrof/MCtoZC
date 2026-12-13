/* SPDX-License-Identifier: MIT */
#ifndef PREFS_PATCH_H
#define PREFS_PATCH_H

#include <stddef.h>
#include <stdint.h>

/*
 * Adapt MeshCore's prefs.json for ZephCore, in place. Two things differ:
 *
 *  - ZephCore treats a file without "zc":{"gps_set":1} as written by firmware
 *    that ran the GPS whatever gps.en said, and forces the GPS on. MeshCore
 *    writes no "zc" object, so "gps_set" (and "pwr_sav_set", the same kind of
 *    marker) are added.
 *  - "gps.int" means different things. MeshCore's repeater stores 0 there (its
 *    sensor poll rate); ZephCore reads it as the duty interval, 0 = always on.
 *    MeshCore's duty setting is "gps.period". If that is above 0 it becomes
 *    gps.int, otherwise gps.int is removed so ZephCore keeps its 48 h default.
 *
 * buf holds len bytes of JSON, cap is its capacity. Returns the new length, or
 * -1 when the text is not a JSON object this code understands (buf is then
 * unchanged).
 */
int prefs_json_patch(uint8_t *buf, size_t len, size_t cap);

#endif
