// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// SSTV pictures from the audio of an FM channel, 8 kHz (docs/spec/sstv.md): the format's code before a picture, the lines
// held in step by their sync pulses, each point's tone. Integer only, no RTOS, no board. Finished rows wait in a queue for
// whoever stores them. The formats and their code are the ones lyra XE1POC's receiver (DM32-nxdn-p25) reads, and PD
#ifndef SSTV_RX_H
#define SSTV_RX_H

#include <stdbool.h>
#include <stdint.h>

#define SSTV_RATE		8000u
#define SSTV_WIDTH		320u
#define SSTV_ROWS_MAX		256u
#define SSTV_PAIR_BYTES		(3u * SSTV_WIDTH)	// two rows: Y, Y, then Cb and Cr of 160 each for both
#define SSTV_QUEUE		4u			// one is being filled
#define SSTV_TAPS		25u
#define SSTV_DELAY		96u	// samples the points are behind the sync pulses, so a line begins where its pulse says
#define SSTV_HOPS		128u
#define SSTV_SYNC_MAX		40u	// 20 ms

enum { SSTV_PD90, SSTV_PD120, SSTV_PD180, SSTV_ROBOT36, SSTV_ROBOT72, SSTV_MARTIN1, SSTV_MARTIN2, SSTV_SCOTTIE1, SSTV_SCOTTIE2,
	SSTV_SCOTTIE_DX, SSTV_MODES };
enum { SSTV_LATE = 1, SSTV_CUT = 2 };	// begun after its start: what is there is the end of it; it ended before its end

typedef struct {
	int16_t re, im;
} sstv_iq_t;

typedef struct {
	uint8_t serial;		// one more for each picture begun; 0 none yet
	uint8_t mode;		// SSTV_PD90...
	uint8_t flags;		// SSTV_LATE, SSTV_CUT
	uint16_t rows;		// received so far, or in all once it has ended
	uint8_t quality;	// percent of the latest lines whose sync pulse was heard
} sstv_info_t;

typedef struct {
	// The band filter, the level
	int16_t in[2u * SSTV_TAPS];
	uint8_t in_at, shift, osc, block_n;
	uint32_t block_sum;
	int32_t under;			// 1/64
	uint32_t all_sum, all;		// 1/256: of everything, squared
	bool clipping;
	uint16_t level;			// of the tones, as they come in
	uint32_t t;			// samples, from 0 at a picture's start or at sstv_rx_init
	sstv_iq_t late[SSTV_DELAY], last;
	uint8_t late_at;
	// The sync tone, at 2 kHz
	int32_t sum_re, sum_im;
	uint8_t sum_n, sync_at;
	sstv_iq_t sync[SSTV_SYNC_MAX];
	// The code before a picture
	uint8_t hop_n, hop_at, part_at, lead;
	int32_t hop_re[4], hop_im[4];
	uint32_t hop_e, lead_bits[3];
	int16_t part_re[4][12], part_im[4][12];
	uint16_t part_e[12];
	uint8_t tone[SSTV_HOPS][3], leader[SSTV_HOPS];
	uint16_t code_best;
	uint8_t code, code_age;
	uint32_t code_t;
	// Pulses heard while no picture is
	uint64_t peak_v;
	uint32_t peak_t, peaks[12];
	uint8_t peak_n;		// (cleared when a picture begins, like all from here to now)
	// A picture
	bool on, edge_done, search;
	uint8_t good, heard_n;		// pulses the clock has, of the latest 32 lines the ones heard
	uint32_t heard;
	uint16_t trk_line, good_line, line, heard_all, quiet;
	int64_t trk_base, base[4];	// 1/65536 samples
	uint32_t period, edge;		// 1/65536 samples; the first pulse's end, samples
	uint64_t best_v;
	uint16_t best_part, pure;	// of 256: the pulse's, the latest ones' on average
	uint32_t best_t, best_before, best_after, before_v;
	bool best_after_due;
	uint8_t seg;
	bool seg_on;
	uint16_t x;
	uint32_t seg_at, seg_len, next;	// 1/256 samples
	int32_t acc_re, acc_im;
	int16_t red;
	uint8_t blue[SSTV_WIDTH / 2u];
	// Out
	sstv_info_t now, ended;		// the picture being received (now.serial != ended.serial), the one before
	volatile uint8_t head, tail;	// of the queue, free running
	uint8_t q_serial[SSTV_QUEUE], q_row[SSTV_QUEUE];	// whose, and its first row / 2
	uint8_t q[SSTV_QUEUE][SSTV_PAIR_BYTES];
	uint16_t dropped;		// row pairs nobody took in time
} sstv_rx_t;

void sstv_rx_init(sstv_rx_t *s);
void sstv_rx_feed(sstv_rx_t *s, const int16_t *pcm, uint16_t n);
void sstv_rx_stop(sstv_rx_t *s);	// the picture being received ends here
static inline bool sstv_rx_receiving(const sstv_rx_t *s) { return s->now.serial != s->ended.serial; }
// The oldest finished pair of rows, NULL none; and it is taken. Another task may
const uint8_t *sstv_rx_pair(const sstv_rx_t *s, uint8_t *serial, uint16_t *row);
void sstv_rx_taken(sstv_rx_t *s);

const char *sstv_mode_name(uint8_t mode);
uint16_t sstv_mode_rows(uint8_t mode);
uint16_t sstv_mode_seconds(uint8_t mode);

#endif
