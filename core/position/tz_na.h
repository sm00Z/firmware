// SPDX-License-Identifier: MIT
// Scanner fork: the local time from a GPS fix, without a fixed offset: the time zone of the position (North America,
// a 0.25-degree grid of the IANA zones) and its daylight saving (the US/Canada rule: from the second Sunday of March
// 02:00 to the first Sunday of November 02:00, local time). Outside the grid: the offset the longitude gives, no DST
#ifndef TZ_NA_H
#define TZ_NA_H
#include <stdbool.h>
#include <stdint.h>

typedef struct {
	int16_t std_min;	// standard time's offset from UTC, minutes
	uint8_t us_dst;		// 1: the US/Canada daylight saving rule applies
} tz_class_t;

// The offset from UTC (minutes, daylight saving included) at a position (degrees x 1e7) at a UTC date (ddmmyy, the
// GPS's RMC date) and time (hhmmss). True when the position is inside the zone grid; false: the longitude's estimate
bool tz_offset_min(int32_t lat_e7, int32_t lon_e7, uint32_t ddmmyy, uint32_t hhmmss, int16_t *out_min);
// The local time and its day: *hh, *mm from utc hhmmss plus off_min, wrapping the day
void tz_local_hm(uint32_t hhmmss, int16_t off_min, uint8_t *hh, uint8_t *mm);

#endif
