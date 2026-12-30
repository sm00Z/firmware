// SPDX-License-Identifier: MIT
// Copyright (c) 2026 N2UGS
// Copyright (c) 2026 The sm00Z Authors (changes)
// A radar of distance rings, or a map's viewport: positions to pixels, clipped lines, places for the names. Used by the
// APRS Map and the boats
#ifndef UI_RADAR_H
#define UI_RADAR_H

#include <stdbool.h>
#include <stdint.h>
#include "gfx.h"
#include "fmt.h"

typedef struct {
	int x0, y0, x1, y1;	// the viewport on the screen
	int32_t cx, cy;		// its center in meters, of the map or from what the radar is centered on
	int32_t scale;		// meters a pixel
	bool bright;
} ui_radar_t;

bool ui_radar_own(int32_t *lat, int32_t *lon);	// our position, with a GPS fix
// Meters east and north of (lat0, lon0)
void ui_radar_offset(int32_t lat0, int32_t lon0, int32_t lat, int32_t lon, int32_t *dx, int32_t *dy);
void ui_radar_px(const ui_radar_t *v, int32_t x, int32_t y, int32_t *px, int32_t *py);
bool ui_radar_clip(const ui_radar_t *v, int32_t *ax, int32_t *ay, int32_t *bx, int32_t *by);	// a line; false: none of it is inside
void ui_radar_dot(int x, int y, int r, color_t c);
// 16 directions and the first again, x and y up of 64, from the east the other way round than a clock
extern const int8_t ui_radar_circle[17][2];
// Three rings around the position (0, 0), the largest that fit, each with its distance as dist writes it
void ui_radar_rings(const ui_radar_t *v, void (*dist)(sbuf_t *b, uint32_t m));

// The names: boxes on the screen, to keep them apart
typedef struct { int16_t x0, y0, x1, y1; } ui_box_t;
bool ui_box_free(const ui_box_t *r, const ui_box_t *taken, uint8_t n, uint8_t skip);

#endif
