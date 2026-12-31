// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Small text builders for the UI (no printf: less flash and stack)
#ifndef UI_FMT_H
#define UI_FMT_H

#include <stdint.h>
#include <stddef.h>
#include "hal_radio.h"
#include "config.h"

// Appends to a fixed buffer, always terminated, silently truncated
typedef struct {
	char *p;
	char *end;	// last usable byte (for the terminator)
} sbuf_t;

void sb_init(sbuf_t *b, char *buf, size_t len);
// Copies src into a buffer of cap bytes, truncated and always terminated: for text that may be a translation
// (i18n.h), whose length isn't known when the code is written
void str_copy(char *dst, size_t cap, const char *src);
void sb_str(sbuf_t *b, const char *s);
void sb_chr(sbuf_t *b, char c);
// Unsigned decimal with at least min_digits digits (zero padded)
void sb_u32(sbuf_t *b, uint32_t v, int min_digits);
void sb_i32(sbuf_t *b, int32_t v);
// Upper-case hex, exactly digits digits (a P25 NAC: 293, F7E)
void sb_hex(sbuf_t *b, uint32_t v, int digits);
// A P25 NAC as the chips say it: "NAC 293"
void sb_nac(sbuf_t *b, uint16_t nac);
// An NXDN RAN and rate as the chips say it: "RAN 1 9600"
void sb_ran(sbuf_t *b, uint8_t ran, bool rate9600);
// MHz with 3 decimals, more (up to 5) when the frequency needs them: 146.520, 446.00625
void sb_freq(sbuf_t *b, uint32_t hz);
// The same with " MHz" after it
void sb_freq_mhz(sbuf_t *b, uint32_t hz);
// CTCSS 100.0, DCS D023N / D023I, empty for none
void sb_tone(sbuf_t *b, const subtone_t *t);
// TX against RX: "Off" when they are the same, else the signed offset, "+600k", "-5M", "+7.6M"
void sb_split(sbuf_t *b, uint32_t rx_hz, uint32_t tx_hz);
// m:ss
void sb_mmss(sbuf_t *b, uint32_t seconds);
void sb_time(sbuf_t *b, uint32_t t);	// "14:05" of seconds since 1970, local time already in them
void sb_date(sbuf_t *b, uint32_t t);	// "12/22"
// Elapsed time as a short age: 45s, 14m, 3h, 2d
void sb_age(sbuf_t *b, uint32_t ms);		// text alternates, longest first (font.h)
void sb_age_long(sbuf_t *b, uint32_t ms);	// "14m ago", no alternates (for wrapped text)
// Degrees from 1e-7 degree units with 4 decimals: -84.3880
void sb_degrees(sbuf_t *b, int32_t e7);
// A latitude or longitude with 6 decimals (0.1 m) and its hemisphere: "33.990512 N"
void sb_coord(sbuf_t *b, int32_t e7, char pos, char neg);
// The nearest of the 8 compass points to a bearing in degrees: "NE"
void sb_compass(sbuf_t *b, uint16_t bearing);
// The units every distance, speed and altitude is shown in (Settings > Display > Units, UI_SET_UNITS): false metric,
// true imperial. The UI sets it from the setting; the builders below read it
#if CONFIG_UNITS
extern bool fmt_imperial;
#else
#define fmt_imperial false
#endif
// A distance: "850 m", "12.3 km", "240 km"; imperial "420 ft" under a tenth of a mile, "7.6 mi", "150 mi"
void sb_distance(sbuf_t *b, uint32_t meters);
// A distance in whole kilometers or miles with no space, for tight rows: "12km", "8mi"
void sb_distance_whole(sbuf_t *b, uint32_t meters);
// A speed: "45 km/h", "28 mph"
void sb_speed(sbuf_t *b, uint32_t kmh);
// An altitude: "1250 m", "4101 ft"
void sb_altitude(sbuf_t *b, int32_t meters);
// A search radius picked from a list of whole kilometers or miles: its unit (" km", " mi") and its length in meters
const char *fmt_radius_unit(void);
uint32_t fmt_radius_m(uint16_t radius);
// A distance and a compass point: "850 m NE", "12.3 km S", "240 km W"; imperial "7.6 mi S"
void sb_range(sbuf_t *b, uint32_t meters, uint16_t bearing);

#endif
