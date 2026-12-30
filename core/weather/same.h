// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Weather radio's digital alerts: SAME (Specific Area Message Encoding) and the 1050 Hz warning alarm tone, from the
// FM receive audio. Written from the public description of the signal (47 CFR 11.31): docs/spec/weather-alerts.md.
//
// The signal: audio FSK, 520.83 bit/s; a 1 is four whole cycles (2083.3 Hz), a 0 three (1562.5 Hz). 8 bits a character,
// lowest first, the eighth 0. A burst is 16 bytes 0xAB, then a header or the end mark, sent three times 1 s apart:
//   ZCZC-ORG-EEE-PSSCCC(-PSSCCC...)+TTTT-JJJHHMM-LLLLLLLL-		up to 31 locations
//   NNNN
// There is no checksum: the three bursts are the only protection.
//
// The design: one oscillator runs at the bit clock; four and three times its phase are the two tones. Every eighth of a
// bit, the last bit's worth of sound is compared at both tones, and the last 64 such bits with the preamble. A match
// gives the bit clock. The rest of the preamble gives each tone's phase, size and noise, so what follows is read
// coherently, each bit with a figure for how sure it is. The bursts' figures are added up, each character in its place
// (from ZCZC), and the header is read from the sum: whole when no single burst is. What the format fixes (a digit's
// upper bits, dashes, the originators, the known events) helps the reading and must fit.
//
// Integer only, no allocation, no static state, no RTOS calls: everything is in same_t.
#ifndef WEATHER_SAME_H
#define WEATHER_SAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SAME_RATE	8000u	// samples a second
#define SAME_LOC_MAX	31u	// all that a header may carry
#define SAME_TEXT_MAX	(30u + 7u * SAME_LOC_MAX)	// a header's characters after "ZCZC-"
#define SAME_ACC_BYTES	(SAME_TEXT_MAX * 3u)		// 6 figures of 4 bits for a character

typedef enum {
	SAME_EV_NONE,		// all samples taken, nothing to tell
	SAME_EV_MESSAGE,	// a header was read: d->u.msg, valid until the next same_feed
	SAME_EV_END,		// the end of a message (NNNN), once for its three bursts
	SAME_EV_ALARM,		// the 1050 Hz warning alarm tone has lasted SAME_ALARM_MS, once for a tone
} same_ev_t;

#define SAME_ALARM_MS	4000u

// How sure a header is
typedef enum {
	SAME_SURE_SINGLE = 1,	// one burst, every bit of it clean
	SAME_SURE_COMBINED,	// read from two or three bursts together; some of it rests on one of them
	SAME_SURE_AGREED,	// every character that matters confirmed by at least two bursts
} same_sure_t;

typedef struct {
	uint8_t n_loc;			// how many (never cut: all 31 fit)
	uint8_t sure;			// same_sure_t
	uint8_t bursts;			// headers heard for it, 1 to 3
	bool repeat;			// the same header as the message before (the station's name aside)
	uint16_t minutes;		// how long it is valid
	uint16_t day;			// issued: day of the year, 1 to 366, UTC
	uint8_t hour, minute;
	char org[4];			// "WXR", "CIV", "EAS", "PEP", "EAN"
	char event[4];			// "TOR"
	char station[9];		// "KXYZ/NWS"; '?' for a character that couldn't be read
	uint32_t loc[SAME_LOC_MAX];	// PSSCCC as a number, 0 to 999999, in the order sent
} same_msg_t;

typedef struct {
	int32_t i, q;
} same_iq_t;

// What is used most, and least far apart, comes first: shorter instructions
typedef struct {
	uint8_t state;
	uint8_t base;		// the eighth of a bit a bit ends with
	uint8_t shift;		// brings the tones to about 9 bits
	uint8_t turn;		// where in the preamble's byte the learning began
	uint8_t bursts;		// added up in u.acc
	uint8_t cand_errs;	// the preamble's best match so far
	uint8_t cand_left;	// eighths of a bit until it is taken, 0: there is none
	uint8_t cand_bits;	// the bits that will have come after it
	bool skip;		// the next bit's end is one already taken
	bool bad;		// this burst has an unclean bit
	bool done;		// reported: what still comes of its bursts is passed over
	bool last_try;
	bool eom;
	bool tone_told;
	uint8_t tone_on;	// blocks of the alarm tone heard, less those missed
	uint16_t bits;		// since the state began
	uint16_t tone_n;
	uint32_t phase;		// of the bit clock, 2^32 a bit
	uint32_t step;		// a sample's
	uint32_t clock;		// step, as the last burst left it
	int32_t slew;		// more for each sample until the next bit
	int32_t dc_q8;
	uint32_t now;		// samples so far
	same_iq_t c[2];		// the tones, space and mark: size and phase in a bit
	uint32_t noise[2];	// at each tone, its power in a bit
	int32_t expect;		// the figure of a clean bit
	int32_t level;		// the figures' mean size
	int32_t held;		// bit 5's figure, which goes with bit 6's
	uint32_t sign, mag0, mag1;	// the last 32 bits and how sure they were, 0 to 3
	uint32_t anchor;	// when the message's first burst was seen
	uint32_t due;		// when a third one would have come
	uint32_t window;	// how long after the first a burst can be one of the three
	uint32_t eom_at;
	uint32_t last;		// the hash of the message before, 0: none
	uint32_t tone_phase;	// the alarm tone's oscillator, its sum over a block, the last block's
	same_iq_t tone, tone_was;
	uint32_t tone_level;
	same_iq_t part[2];	// the eighth of a bit being added up, at both tones
	same_iq_t sum[2];	// the last 8 of them
	int16_t ring[8][2][2];
	uint32_t hist[8], older[8];	// the last 64 bits at each of 8 bit clocks
	union {
		uint8_t acc[SAME_ACC_BYTES];	// the bursts' figures added up, 4 bits each, 8: nothing known
		same_msg_t msg;			// read from them, in their place
	} u;
} same_t;

void same_init(same_t *d);
// The audio starts anew (another channel): forgets everything but the message before, so a repeat is still known
void same_reset(same_t *d);
// Takes samples up to the first event and returns how many it took; *ev says what happened. Call again with the rest:
//	while (n > 0) { size_t k = same_feed(d, pcm, n, &ev); pcm += k; n -= k; if (ev == ...) ... }
size_t same_feed(same_t *d, const int16_t *pcm, size_t n, same_ev_t *ev);

// Does a message's location (PSSCCC) cover this place? 000000 is the whole country, SS000 a whole state, and a part of
// a county (P) covers the county asked for without a part. A place's own part must match when both name one.
bool same_loc_covers(uint32_t sent, uint32_t place);
bool same_covers(const same_msg_t *m, uint32_t place);

#endif
