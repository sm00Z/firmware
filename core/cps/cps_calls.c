// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The calls recorded and the call log, read by a computer (cps_calls.h)
#include "config.h"
#if CONFIG_CALL_RECORD && CONFIG_CPS_FAST
#include <string.h>
#include "cps/cps_calls.h"
#include "debuglink/debuglink_proto.h"
#include "dmr/ambe/ambeVoice.h"
#include "hal_vocoder.h"
#include "board.h"
#include "radio/radio_rec.h"
#include "storage/callhist.h"
#include "storage/callrec.h"
#include "storage/tracelog.h"

#define GONE_MS		3000u	// no request for so long: the computer went away
#define PCM_RING	12u	// blocks of 20 ms decoded ahead of the cable
#define SAMPLES		160u

#define LOAD(x)		__atomic_load_n(&(x), __ATOMIC_ACQUIRE)
#define STORE(x, v)	__atomic_store_n(&(x), (v), __ATOMIC_RELEASE)

// A recording decoded for the computer. The audio callback fills the ring, the host link task empties it
static struct {
	bool on, ran;
	uint8_t serial, why;
	uint32_t call, last_ms;
	uint8_t head, tail;
	uint8_t ring[PCM_RING][CPSC_BLOCK];
} pcm;

static void put16(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}
static void put32(uint8_t *p, uint32_t v)
{
	put16(p, v);
	put16(p + 2, v >> 16);
}
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t get32(const uint8_t *p) { return get16(p) | (uint32_t)get16(p + 2) << 16; }

static void put_ref(uint8_t *p, const callrec_ref_t *r)
{
	put32(p, r->call);
	put32(p + 4, r->lap);
	put32(p + 8, r->first_lap);
	put16(p + 12, r->sector);
	put16(p + 14, r->first_sector);
	put16(p + 16, r->pages);
	p[18] = r->page;
	p[19] = r->first_page;
}

static void get_ref(const uint8_t *p, callrec_ref_t *r)
{
	*r = (callrec_ref_t){ .call = get32(p), .lap = get32(p + 4), .first_lap = get32(p + 8), .sector = get16(p + 12),
			      .first_sector = get16(p + 14), .pages = get16(p + 16), .page = p[18], .first_page = p[19] };
}

static void put_call(uint8_t *p, const callrec_info_t *i)
{
	put32(p, i->time);
	put32(p + 4, i->dst);
	put32(p + 8, i->src);
	put16(p + 12, i->channel);
	put16(p + 14, i->frames);
	p[16] = i->codec;
	p[17] = i->flags;
	p[18] = i->prio;
	p[19] = i->rfss;
	p[20] = i->site;
	p[21] = i->system;
	p[22] = (uint8_t)i->tz;
	p[23] = 0;
}

static void get_call(const uint8_t *p, callrec_info_t *i)
{
	*i = (callrec_info_t){ .time = get32(p), .dst = get32(p + 4), .src = get32(p + 8), .channel = get16(p + 12),
			       .frames = get16(p + 14), .codec = p[16], .flags = p[17], .prio = p[18], .rfss = p[19], .site = p[20],
			       .system = p[21], .tz = (int8_t)p[22] };
}

// --- Decoded sound: the audio callback ---

static uint8_t tap(const int16_t *spk)
{
	static int32_t pred;
	static uint8_t index;
	static const uint16_t steps[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
		73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
		724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026,
		4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
		22385, 24623, 27086, 29794, 32767 };
	static const int8_t moves[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
	uint8_t h = pcm.head;
	if (!radio_rec_playing())
		return AMBE_TAP_NONE;		// a call on the air: the speaker's
	if ((uint8_t)(h - LOAD(pcm.tail)) >= PCM_RING)
		return AMBE_TAP_WAIT;
	if (spk == NULL)
		return AMBE_TAP_TAKE;
	uint8_t *b = pcm.ring[h % PCM_RING];
	put16(b, (uint32_t)pred);
	b[2] = index;
	b[3] = 0;
	for (uint8_t i = 0; i < SAMPLES; i++) {
		int32_t step = steps[index], d = spk[i] - pred, got = step >> 3;
		uint8_t n = 0;
		if (d < 0) {
			n = 8;
			d = -d;
		}
		for (uint8_t bit = 4; bit != 0; bit >>= 1, step >>= 1) {
			if (d >= step) {
				n |= bit;
				d -= step;
				got += step;
			}
		}
		pred += n & 8 ? -got : got;
		pred = pred > 32767 ? 32767 : pred < -32768 ? -32768 : pred;
		int8_t x = (int8_t)(index + moves[n & 7]);
		index = (uint8_t)(x < 0 ? 0 : x > 88 ? 88 : x);
		if (i & 1)
			b[4 + i / 2] |= (uint8_t)(n << 4);
		else
			b[4 + i / 2] = n;
	}
	STORE(pcm.head, (uint8_t)(h + 1u));
	return AMBE_TAP_TAKE;
}

// --- Requests ---

static size_t only(uint8_t *out, uint8_t st)
{
	out[0] = st;
	return 1;
}

static void pcm_off(void)
{
	pcm.on = false;
	ambeVoiceSetTap(NULL);
}

// Whether it still plays, and why not
static uint8_t pcm_state(void)
{
	radio_rec_view_t v;
	radio_rec_view(&v);
	if (pcm.on) {
		if (v.state != RADIO_REC_IDLE && v.ref.call == pcm.call)
			pcm.ran = true;
		else if (pcm.ran || v.serial != pcm.serial || v.state != RADIO_REC_IDLE) {
			pcm.why = v.serial != pcm.serial ? v.why : pcm.ran ? RADIO_REC_WHY_NONE : RADIO_REC_WHY_BUSY;
			pcm_off();
			pcm.ran = true;
		}
	}
	return pcm.on ? CPSC_PCM_RUNS : pcm.ran ? CPSC_PCM_DONE : CPSC_PCM_IDLE;
}

static size_t op_pcm(const uint8_t *a, uint16_t n, uint8_t *out, size_t cap, uint32_t now)
{
	if (n < 1)
		return only(out, DL_ST_BAD_ARG);
	pcm.last_ms = now;
	if (a[0] == CPSC_PCM_START) {
		callrec_ref_t r;
		callrec_info_t i;
		radio_rec_view_t v;
		if (n != 1u + CPSC_REF + CPSC_CALL)
			return only(out, DL_ST_BAD_ARG);
		if (radio_rec_playing())
			return only(out, DL_ST_BUSY);
		get_ref(a + 1, &r);
		get_call(a + 1 + CPSC_REF, &i);
		if (i.codec != CALLREC_AMBE)
			return only(out, DL_ST_BAD_ARG);
		radio_rec_view(&v);
		pcm_off();
		pcm.serial = v.serial;
		pcm.call = r.call;
		pcm.why = 0;
		pcm.ran = false;
		pcm.head = pcm.tail = 0;
		pcm.on = true;
		ambeVoiceSetTap(tap);
		radio_rec_play(&r, &i);
	} else if (a[0] == CPSC_PCM_STOP) {
		if (pcm.on)
			radio_rec_stop();
		pcm_off();
		pcm.ran = false;
		pcm.tail = pcm.head;
		return only(out, DL_ST_OK);
	}
	out[0] = DL_ST_OK;
	out[1] = pcm_state();		// before the blocks: done means these are the last, or none is left
	out[2] = pcm.why;
	uint8_t t = pcm.tail, k = 0;
	size_t w = 4;
	while (t != LOAD(pcm.head) && w + CPSC_BLOCK <= cap && k < 11u) {
		memcpy(out + w, pcm.ring[t % PCM_RING], CPSC_BLOCK);
		w += CPSC_BLOCK;
		k++;
		STORE(pcm.tail, ++t);
	}
	if (t != LOAD(pcm.head) && out[1] == CPSC_PCM_DONE)
		out[1] = CPSC_PCM_RUNS;
	out[3] = k;
	return w;
}

static size_t op_info(uint8_t *out)
{
	callrec_stats_t s;
	uint32_t at[4];
	callrec_stats(&s);
	radio_rec_area(at);
	out[0] = DL_ST_OK;
	out[1] = CPSC_VERSION;
	out[2] = (uint8_t)((s.ready ? 1u : 0) | (board.vocoder != NULL && board.vocoder->present() ? 2u : 0));
	put16(out + 3, s.sectors);
	put16(out + 5, s.locked);
	put16(out + 7, s.bad);
	put32(out + 9, s.lost);
	put32(out + 13, s.lap);
	put32(out + 17, callhist_count());
	put32(out + 21, callhist_last());
	put32(out + 25, board.flash->map->history_size / 32u);
	for (uint8_t k = 0; k < 4; k++)
		put32(out + 29 + 4 * k, at[k]);
	return 45;
}

size_t cps_calls_cmd(const uint8_t *req, uint16_t len, uint8_t *out, size_t cap, uint32_t now)
{
	const uint8_t *a = req + 1;
	uint16_t n = (uint16_t)(len - 1u);
	callrec_ref_t r;
	callrec_info_t i;
	size_t w;
	uint8_t k = 0;
	if (cap > 1000u)
		cap = 1000u;
	switch (req[0]) {
	case CPSC_OP_INFO:
		return op_info(out);
	case CPSC_OP_LIST:
		if (n != CPSC_REF + 1u)
			return only(out, DL_ST_BAD_ARG);
		get_ref(a, &r);
		for (w = 2; k < a[CPSC_REF] && w + CPSC_REF + CPSC_CALL <= cap && callrec_prev(&r, &i); k++) {
			put_ref(out + w, &r);
			put_call(out + w + CPSC_REF, &i);
			w += CPSC_REF + CPSC_CALL;
		}
		break;
	case CPSC_OP_READ: {
		if (n != CPSC_REF + 3u || (a[CPSC_REF] != CALLREC_IMBE && a[CPSC_REF] != CALLREC_AMBE))
			return only(out, DL_ST_BAD_ARG);
		get_ref(a, &r);
		uint8_t size = a[CPSC_REF] == CALLREC_IMBE ? 11u : 7u;
		uint16_t at = get16(a + CPSC_REF + 1);
		k = callrec_read(&r, a[CPSC_REF], at, out + 4, (uint8_t)((cap - 4u) / CALLREC_FRAME_MAX));
		for (uint8_t f = 1; f < k && size != CALLREC_FRAME_MAX; f++)
			memmove(out + 4u + f * size, out + 4u + f * CALLREC_FRAME_MAX, size);
		out[0] = DL_ST_OK;
		put16(out + 1, at);
		out[3] = k;
		return 4u + (size_t)k * size;
	}
	case CPSC_OP_LOG: {
		if (n != 5)
			return only(out, DL_ST_BAD_ARG);
		uint32_t e = get32(a), last = callhist_last(), count = callhist_count();
		e = e == 0 || e > last ? last : e;
		for (w = 2; k < a[4] && w + 4u + CPSC_CALL <= cap && e != 0 && last - e < count; k++, e--) {
			if (!callhist_get(e, &i))
				memset(&i, 0, sizeof i);	// cut by a power-off
			put32(out + w, e);
			put_call(out + w + 4, &i);
			w += 4u + CPSC_CALL;
		}
		break;
	}
#if CONFIG_TRACE_LOG
	case CPSC_OP_TRACE: {
		if (n != 5)
			return only(out, DL_ST_BAD_ARG);
		uint32_t e = get32(a), last = tracelog_last(), count = tracelog_count();
		e = e == 0 || e > last ? last : e;
		for (w = 2; k < a[4] && w + 4u + TRACE_CONTENT <= cap && e != 0 && last - e < count; k++, e--) {
			if (!tracelog_get(e, out + w + 4))
				memset(out + w + 4, 0, TRACE_CONTENT);
			put32(out + w, e);
			w += 4u + TRACE_CONTENT;
		}
		break;
	}
#endif
	case CPSC_OP_PCM:
		return op_pcm(a, n, out, cap, now);
	case CPSC_OP_SET:
#if CONFIG_TRACE_LOG
		if (n >= 1 && a[0] == CPSC_SET_CLEAR_TRACE) {
			tracelog_clear();
			return only(out, DL_ST_OK);
		}
#endif
		if (n < 1 || a[0] > CPSC_SET_CLEAR_LOG || (a[0] != CPSC_SET_CLEAR_LOG && n != 1u + CPSC_REF))
			return only(out, DL_ST_BAD_ARG);
		if (a[0] == CPSC_SET_CLEAR_LOG) {
			callhist_clear();
			return only(out, DL_ST_OK);
		}
		get_ref(a + 1, &r);
		return only(out, (a[0] == CPSC_SET_DELETE ? callrec_delete(&r) : callrec_lock(&r, a[0] == CPSC_SET_LOCK)) ?
				 DL_ST_OK : DL_ST_UNAVAILABLE);
	default:
		return only(out, DL_ST_BAD_ARG);
	}
	out[0] = DL_ST_OK;
	out[1] = k;
	return w;
}

void cps_calls_tick(uint32_t now)
{
	if (!pcm.on)
		return;
	(void)pcm_state();
	if (pcm.on && now - pcm.last_ms > GONE_MS) {
		radio_rec_stop();
		pcm_off();
	}
}
#endif
