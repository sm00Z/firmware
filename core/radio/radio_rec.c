// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Calls recorded and played (radio_rec.h)
#include "config.h"
#if CONFIG_CALL_RECORD
#include "radio/radio_rec.h"
#include <string.h>
#include "board.h"
#if CONFIG_SSTV
#include "sstv/sstv_store.h"
#endif
#include "hal_time.h"
#include "storage/storage.h"
#include "storage/callhist.h"
#include "storage/alertlog.h"
#include "storage/heardlog.h"
#include "storage/tracelog.h"
#include "codeplug/codeplug.h"
#include "codeplug/codeplug_kv.h"
#include "codeplug/dmr_iddb.h"
#include "dmr/ambe/ambeVoice.h"
#if CONFIG_P25
#include "p25/p25Voice.h"
#include "radio/radio_p25.h"
#endif
#if CONFIG_P25_TRUNK
#include "p25/p25_sys_edit.h"
#endif
#if CONFIG_GPS
#include "position/position.h"
#include "position/tz_na.h"
#endif
#if CONFIG_APRS_MAP
#include "aprs/aprs_map.h"
#endif
#if CONFIG_CPS_FAST
#include "cps/cps_fast.h"
#endif
#if CONFIG_CPS_OPENFW
#include "cps/cps_openfw.h"
#endif

#ifndef CALL_QUEUE_BYTES
#define CALL_QUEUE_BYTES	4800u	// 8 s of P25, 12 s of DMR: a slow erase, with more to come right after it
#endif
#define PAUSE_MS	2000u		// a priority look takes 250 ms, and the next voice unit 180 more
#define MIN_FRAMES	15u		// a shorter one isn't kept
#define SAME		8u		// contacts with one ID looked at, at most
#define RING		32u		// frames read ahead for playback: 640 ms, a power of two
#define PRIME		18u		// ... before it starts
#define DB_ROOM		0xB8000u	// the ID database's second area, from the codeplug's "flash" image
#define MAP_ROOM	0x200000u	// the map's place, up to that image's end
#define FM_HANG_MS	1000u		// an analog call goes on when the squelch opens again within it
#define FM_LONGEST	15000u		// frames: a channel that never closes (a weather station) fills a recording every 5 minutes
#define SHARE_MS	3000u		// a new share is used when the setting has rested so long
#define NEW_CALLS	8u		// waiting for the history: a power of two

#define LOAD(x)		__atomic_load_n(&(x), __ATOMIC_ACQUIRE)
#define STORE(x, v)	__atomic_store_n(&(x), (v), __ATOMIC_RELEASE)

#ifdef VOICE_MEM_SECTION
__attribute__((section(VOICE_MEM_SECTION), aligned(4)))	// not cleared at the start: callrec_begin starts it empty
#endif
static uint8_t queue[CALL_QUEUE_BYTES];

static volatile uint8_t mode;
static struct { uint16_t channel; uint8_t system; } chan;

// The call being heard: the voice path's task
static struct {
	bool on, kept;			// kept: being recorded
	bool analog;			// FM or AM: dst 0, src its frequency; not in the call log
	bool am;
	bool p25;			// Phase 2's voice is half rate too: the codec doesn't tell a DMR call
	uint16_t missed;		// frames before the recording began: an emergency known late
	bool paused, back;		// radio_rec_pause; gone on with after one
	uint32_t paused_ms;
	uint8_t codec;
	uint16_t frames;
	radio_rec_call_t c;
} live;
// ... its priority on the network's other systems, and whether its talk group is one chosen: asked by the voice path's task, answered by the housekeeping task
static struct {
	volatile uint32_t want;		// talk group, 0 none
	volatile uint8_t seq, done;	// of the call asked for, and answered
	volatile uint8_t prio;
	volatile bool pick;
} look;
static struct { callrec_info_t i[NEW_CALLS]; uint8_t head, tail; } fresh;

// The recording played. The housekeeping task starts it (from IDLE) and fills the ring; the radio task plays and ends it
static struct {
	volatile uint8_t state, why, serial;
	volatile uint8_t head, tail;
	volatile bool all;		// the ring has its last frame
	volatile bool stop;
	bool p25_borrowed;		// P25's voice path runs only for this
	bool ended;
	uint16_t next;			// the frame read next
	uint16_t at;
	callrec_ref_t ref;
	callrec_info_t info;
	uint8_t ring[RING][CALLREC_FRAME_MAX];
} play;
static struct { volatile uint8_t want; uint8_t done; bool last; callrec_ref_t ref; callrec_info_t info; } ask;

static struct { uint32_t s, ms; } clock_at;
static int8_t tz = CALLREC_TZ_NONE;
static bool area_known, held;		// the recordings' area is set; a computer was writing the flash at the last poll
static uint32_t area_serial;		// the codeplug it was set for
static uint32_t area_at[4];

#if CONFIG_FM_RECORD
#define FM_FRAME	160u
_Static_assert(sizeof ((p25_voice_mem_t *)0)->q >= FM_FRAME * sizeof(int16_t), "a frame's samples fit the unused queue");
static struct {
	p25_voice_mem_t *m;		// NULL: not recording
	imbe_enc_mem_t enc;
	uint16_t n;			// samples waiting for a whole frame
	uint32_t heard_ms;
} fm;
static struct { volatile uint8_t want; uint8_t seen, used; uint32_t ms; } share;
#endif

void radio_rec_init(void)
{
	memset(&live, 0, sizeof live);
	memset((void *)&look, 0, sizeof look);
	memset(&fresh, 0, sizeof fresh);
	memset(&play, 0, sizeof play);
	memset(&ask, 0, sizeof ask);
	area_known = held = false;
#if CONFIG_FM_RECORD
	fm.m = NULL;
	share.used = 0;
#endif
	callrec_begin(queue, sizeof queue);
	callhist_init();
#if CONFIG_ALERTS
	alertlog_init();
#endif
#if CONFIG_HEARD_LISTS
	heardlog_init();
#endif
#if CONFIG_TRACE_LOG
	tracelog_init();
#endif
}

void radio_rec_set_mode(uint8_t m) { mode = m < RADIO_REC_MODES ? m : RADIO_REC_ALL; }

void radio_rec_channel(uint16_t number, uint8_t system)
{
#if CONFIG_FM_RECORD
	radio_rec_fm_end();	// the last channel's; what comes next may need the memory
#endif
	chan.channel = number;
	chan.system = system;
}

// --- The voice path's task ---

static uint8_t live_prio(void)
{
	return live.c.prio != 0 ? live.c.prio : LOAD(look.done) == look.seq ? look.prio : 0;
}

// Whether the setting wants this call: 1, 0, or -1 not known yet
static int wanted(void)
{
	bool known = LOAD(look.done) == look.seq;
	if (live.analog)
		return mode != RADIO_REC_OFF;
	switch (mode) {
	case RADIO_REC_OFF:
		return 0;
	case RADIO_REC_PRIO:
		return live_prio() != 0 ? 1 : live.c.dst != 0 && (known || look.want == 0) ? 0 : -1;
	case RADIO_REC_PICK:
		return live.c.emergency ? 1 : live.c.unit ? 0 : live.c.dst == 0 || !known ? -1 : look.pick;
	default:
		return 1;
	}
}

static void start(uint8_t codec, bool p25)
{
	if (live.on)
		radio_rec_end(true);
	memset(&live, 0, sizeof live);
	live.on = true;
	live.analog = (codec & CALLREC_ANALOG) != 0;
	live.codec = codec & (uint8_t)~CALLREC_ANALOG;
	live.p25 = p25;
	live.c.rfss = live.c.site = 0xFF;
	look.want = 0;
	STORE(look.seq, (uint8_t)(look.seq + 1u));
	live.kept = mode != RADIO_REC_OFF && !(mode == RADIO_REC_PRIO && !p25 && !live.analog);
	if (live.kept)
		callrec_start(codec);
}

void radio_rec_start(uint8_t codec) { start(codec, codec == CALLREC_IMBE); }

void radio_rec_note(const radio_rec_call_t *c)
{
	if (!live.on)
		return;
	radio_rec_call_t n = *c;
	if (live.back && n.src != 0 && live.c.src != 0 && n.src != live.c.src)
		start(live.codec, live.p25);	// someone else talks by now
	if (n.src == 0 && n.dst == live.c.dst)
		n.src = live.c.src;
	c = &n;
	if (n.dst == live.c.dst && live.c.emergency)
		n.emergency = true;
	if (c->dst != live.c.dst && c->dst != 0 && !c->unit &&
	    (mode == RADIO_REC_PICK || (c->prio == 0 && live.p25 && chan.system != 0xFF))) {
		look.want = 0;
		STORE(look.seq, (uint8_t)(look.seq + 1u));
		STORE(look.want, c->dst);
	}
	live.c = *c;
	if (mode == RADIO_REC_PICK && live.c.emergency && !live.kept) {
		live.kept = true;	// it wasn't a chosen talk group's: recorded from here on
		live.missed = live.frames;
		callrec_start(live.codec);
	}
}

void radio_rec_frame(const uint8_t *f)
{
	if (!live.on)
		return;
	if (live.frames < UINT16_MAX)
		live.frames++;
	if (live.kept && wanted() == 0) {
		live.kept = false;	// no priority on any of the systems, or not chosen
		callrec_end(NULL);
	}
	if (live.kept)
		(void)callrec_frame(f);
}

void radio_rec_end(bool keep)
{
	if (!live.on)
		return;
	live.on = false;
	keep = keep && live.frames >= MIN_FRAMES;
	uint32_t t = radio_rec_time(hal_millis());
	callrec_info_t i = { .time = t != 0 ? t - live.frames / 50u : 0, .dst = live.c.dst, .src = live.c.src, .channel = chan.channel,
			     .frames = live.frames, .codec = live.codec, .prio = live_prio(), .rfss = live.c.rfss, .site = live.c.site,
			     .system = chan.system, .tz = tz };
	i.flags = (uint8_t)((live.c.unit ? CALLREC_F_UNIT : 0) | (live.c.emergency ? CALLREC_F_EMERGENCY : 0));
	if (live.analog)
		i.flags = (uint8_t)(CALLREC_F_ANALOG | (live.am ? CALLREC_F_AM : 0));
	if (live.kept) {
		callrec_info_t r = i;
		int w = wanted();
		// One so short that nobody has looked yet is kept when its talk group is known
		bool rec = keep && (w > 0 || (w < 0 && mode == RADIO_REC_PICK && live.c.dst != 0));
		r.frames = (uint16_t)(live.frames - live.missed);
		if (r.time != 0)
			r.time += live.missed / 50u;
		callrec_end(rec && r.frames >= MIN_FRAMES ? &r : NULL);
	}
	uint8_t h = fresh.head;
	if (keep && !live.analog && (uint8_t)(h - LOAD(fresh.tail)) < NEW_CALLS) {
		fresh.i[h % NEW_CALLS] = i;
		STORE(fresh.head, (uint8_t)(h + 1u));
	}
}

void radio_rec_pause(void)
{
	live.paused = live.on;
	live.paused_ms = hal_millis();
}

void radio_rec_left(void)
{
	if (live.on && live.paused && hal_millis() - live.paused_ms > PAUSE_MS)
		radio_rec_end(true);
}

void radio_rec_resume(uint8_t codec, uint32_t dst)
{
	radio_rec_left();
	if (live.on && live.paused && live.codec == codec && live.c.dst == dst) {
		live.paused = false;
		live.back = true;
	} else {
		start(codec, true);
	}
}

#if CONFIG_FM_RECORD
// --- FM and AM: the radio task ---

void radio_rec_set_share(uint8_t percent) { STORE(share.want, percent <= 100u ? percent : 0); }

bool radio_rec_fm_wanted(void) { return LOAD(share.want) != 0 && mode != RADIO_REC_OFF; }

void radio_rec_fm_end(void)
{
	if (fm.m == NULL)
		return;
	fm.m = NULL;
	if (live.analog)
		radio_rec_end(true);
}

static bool fm_begin(const radio_rec_fm_t *c)
{
	p25_voice_mem_t *m = LOAD(play.state) == RADIO_REC_PLAYING ? NULL : radio_p25_voice_mem();
	if (m == NULL)
		return false;		// a recording plays from it, or P25 runs
	memset(m, 0, sizeof *m);
	fm.m = m;
	fm.n = 0;
	fm.enc = (imbe_enc_mem_t){ .s = &m->st.q, .est = &m->est, .p = &m->pr, .buf = m->buf };
	imbe_enc_init(&fm.enc);
	radio_rec_start(CALLREC_IMBE | CALLREC_ANALOG);
	live.am = c->am;
	live.c.src = c->hz;
	return true;
}

__attribute__((noinline)) void radio_rec_fm(const radio_rec_fm_t *c, const int16_t *pcm, uint16_t n)
{
	if (!c->open) {
		if (fm.m != NULL && c->now_ms - fm.heard_ms >= FM_HANG_MS)
			radio_rec_fm_end();
		return;
	}
	if (fm.m != NULL && (live.c.src != c->hz || live.frames >= FM_LONGEST))
		radio_rec_fm_end();
	if (fm.m == NULL && !fm_begin(c))
		return;
	fm.heard_ms = c->now_ms;
	int16_t *frame = (int16_t *)(void *)fm.m->q;
	while (n != 0) {
		uint16_t k = (uint16_t)(FM_FRAME - fm.n);
		k = k < n ? k : n;
		memcpy(&frame[fm.n], pcm, k * sizeof *pcm);
		pcm += k;
		n = (uint16_t)(n - k);
		fm.n = (uint16_t)(fm.n + k);
		if (fm.n == FM_FRAME) {
			uint8_t f[IMBE_BYTES];
			fm.n = 0;
			imbe_enc_frame(&fm.enc, frame, f);
			radio_rec_frame(f);
		}
	}
}
#endif

static const dmr_caller_t *caller;	// kept by the call stack while the call runs
static bool passed;			// the voice path has this call

static bool caller_clear(void) { return caller == NULL || (!caller->encrypted && !caller->pi_header); }

static void dmr_note(void)
{
	if (caller != NULL)
		radio_rec_note(&(radio_rec_call_t){ .dst = caller->dst, .src = caller->src, .unit = !caller->group,
						    .emergency = caller->emergency, .rfss = 0xFF, .site = 0xFF });
}

static void sink_begin(const dmr_caller_t *c, void *ctx)
{
	(void)ctx;
	caller = c;
	radio_rec_start(CALLREC_AMBE);
	dmr_note();
	passed = play.state != RADIO_REC_PLAYING;
	if (passed)
		ambeVoiceSink()->begin(c, ambeVoiceSink()->ctx);
}

static void sink_frame(const uint8_t ambe72[DMR_AMBE_FRAME_BYTES], void *ctx)
{
	(void)ctx;
	if (!live.on)
		sink_begin(NULL, NULL);
	if (caller != NULL && (caller->dst != live.c.dst || (caller->emergency && !live.c.emergency)))
		dmr_note();		// known since: who it is for decides whether it is recorded
	if (!caller_clear()) {
		radio_rec_end(false);	// its header came after the start: not a call to keep
	} else {
		uint8_t f[7];
		bool ok = ambeVoicePack(ambe72, f);
		radio_rec_frame(ok ? f : NULL);
	}
	if (play.state != RADIO_REC_PLAYING) {
		passed = true;
		ambeVoiceSink()->frame(ambe72, ambeVoiceSink()->ctx);
	}
}

static void sink_lost(void *ctx)
{
	(void)ctx;
	radio_rec_frame(NULL);
	if (play.state != RADIO_REC_PLAYING && passed)
		ambeVoiceSink()->lost(ambeVoiceSink()->ctx);
}

static void sink_end(void *ctx)
{
	(void)ctx;
	dmr_note();			// a talker heard late
	radio_rec_end(caller_clear());
	caller = NULL;
	if (play.state != RADIO_REC_PLAYING && passed)
		ambeVoiceSink()->end(ambeVoiceSink()->ctx);
	passed = false;
}

const dmr_voice_sink_t *radio_rec_dmr_sink(void)
{
	static const dmr_voice_sink_t s = { sink_begin, sink_frame, sink_lost, sink_end, NULL };
	return &s;
}

// --- Playback: the radio task ---

static void why(uint8_t w)
{
	play.why = w;
	play.serial++;
}

static bool path_open(bool dmr)
{
	play.p25_borrowed = false;
	play.ended = false;
	if (play.info.codec == CALLREC_AMBE) {
#if CONFIG_P25 && CONFIG_IMBE
		p25VoiceHold(true, false);
#endif
		if (ambeVoicePlayBegin())
			return true;
#if CONFIG_P25 && CONFIG_IMBE
		p25VoiceHold(false, false);
#endif
		return false;
	}
#if CONFIG_P25 && CONFIG_IMBE
#if CONFIG_FM_RECORD
	radio_rec_fm_end();	// the call just over has the memory still
#endif
	if (!radio_p25_running()) {
		p25_voice_mem_t *m = radio_p25_voice_mem();
		if (m == NULL)
			return false;
		if (dmr || ambeVoiceStreaming())
			ambeVoiceStop();
		p25VoiceBegin(m, P25_VOICE_PRIME);
		play.p25_borrowed = true;
	}
	p25VoiceHold(true, true);
	return true;
#else
	return false;
#endif
}

static void path_close(bool dmr)
{
	if (play.info.codec == CALLREC_AMBE) {
		ambeVoicePlayEnd(true);
		if (!dmr)
			ambeVoiceStop();
	}
#if CONFIG_P25 && CONFIG_IMBE
	p25VoiceHold(false, false);
	if (play.p25_borrowed)
		p25VoiceEnd();
#endif
}

static bool to_path(const uint8_t *f)
{
	bool lost = f[0] == 0xFF && f[6] == 0xFF;	// seven or eleven of them: no frame has its last bits set
	if (play.info.codec == CALLREC_AMBE)
		return ambeVoicePlay(lost ? NULL : f);
#if CONFIG_P25 && CONFIG_IMBE
	for (uint8_t i = 0; lost && i < CALLREC_FRAME_MAX; i++)
		lost = f[i] == 0xFF;
	return p25VoicePlay(lost ? NULL : f);
#else
	return true;
#endif
}

static bool path_dmr;	// as the path was opened

static void finish(uint8_t w)
{
	if (play.state == RADIO_REC_PLAYING)
		path_close(path_dmr);
	if (w != RADIO_REC_WHY_NONE)
		why(w);
	play.stop = false;
	STORE(play.state, RADIO_REC_IDLE);
}

void radio_rec_cancel(void)
{
	if (play.state != RADIO_REC_IDLE)
		finish(RADIO_REC_WHY_NONE);
}

void radio_rec_tick(const radio_rec_now_t *n)
{
	uint8_t s = LOAD(play.state);
	if (s == RADIO_REC_IDLE)
		return;
	if (play.stop) {
		finish(RADIO_REC_WHY_NONE);
		return;
	}
	if (live.on && !live.paused && live_prio() == 1u) {
		finish(RADIO_REC_WHY_PRIO);	// a Priority 1 call is heard at once
		return;
	}
	if (!n->can) {
		finish(RADIO_REC_WHY_BUSY);
		return;
	}
	uint8_t t = play.tail;
	bool all = LOAD(play.all);
	uint8_t have = (uint8_t)(LOAD(play.head) - t);
	if (s == RADIO_REC_LOADING) {
		if (have < PRIME && !all)
			return;
		if (have == 0) {
			finish(RADIO_REC_WHY_GONE);
			return;
		}
		path_dmr = n->dmr;
		STORE(play.state, RADIO_REC_PLAYING);	// first: a call coming in leaves the voice path alone from here on
		if (!path_open(n->dmr)) {
			STORE(play.state, RADIO_REC_LOADING);
			finish(RADIO_REC_WHY_CODEC);
			return;
		}
	}
	while (have != 0 && to_path(play.ring[t % RING])) {
		play.at++;
		have--;
		STORE(play.tail, ++t);
	}
	if (have != 0 || !all)
		return;
	if (!play.ended) {
		play.ended = true;
		if (play.info.codec == CALLREC_AMBE)
			ambeVoicePlayEnd(false);
#if CONFIG_P25 && CONFIG_IMBE
		else
			p25VoicePlayEnd();
#endif
		return;
	}
	bool over = true;
	if (play.info.codec == CALLREC_AMBE)
		over = ambeVoicePlayed();
#if CONFIG_P25 && CONFIG_IMBE
	else
		over = p25VoicePlayed();
#endif
	if (over && (board.audio == NULL || board.audio->spk_pending == NULL || !board.audio->spk_pending()))
		finish(RADIO_REC_WHY_NONE);
}

// --- The housekeeping task ---

static void clock_poll(uint32_t now)
{
#if CONFIG_GPS
	position_gps_t g;
	uint32_t s;
	if (!position_gps(&g, now) || !g.fix || (s = position_gps_utc(&g)) == 0)
		return;
	int16_t off;
	(void)tz_offset_min(g.lat, g.lon, g.date, g.utc_hms, &off);
	tz = (int8_t)(off / 15);
	// Its time was right when the last fix came, which is up to a minute ago once the satellites are lost: counted from then.
	// The clock kept here goes on unless it is off by more than 3 s, in two fixes one after the other: at midnight the hour can
	// come a moment before the date
	static uint32_t doubt_ms;	// the fix that said so first, 0 none
	uint32_t is = radio_rec_time(g.ms);
	bool other = s - is + 3u > 6u;
	if (is == 0 || (other && doubt_ms != 0 && doubt_ms != g.ms)) {
		other = false;
		clock_at.ms = g.ms;
		STORE(clock_at.s, s);
	}
	doubt_ms = other ? g.ms : 0;
#else
	(void)now;
#endif
}

int8_t radio_rec_tz(void) { return tz; }

uint32_t radio_rec_time(uint32_t now)
{
	uint32_t s = LOAD(clock_at.s);
	return s != 0 ? s + (now - clock_at.ms) / 1000u : 0;
}

static bool map_end(uint32_t base, uint32_t *end)
{
	uint8_t h[12];
	if (!board.flash->read(base, h, sizeof h) || memcmp(h, "N2MP", 4) != 0)
		return false;
	uint32_t n = h[8] | (uint32_t)h[9] << 8 | (uint32_t)h[10] << 16 | (uint32_t)h[11] << 24;
	*end = base + (n > MAP_ROOM ? MAP_ROOM : n);
	return true;
}

// What the names and the map leave
static void area(void)
{
	const hal_flash_map_t *m = board.flash->map;
	uint32_t lo = m->openfw_flash + DB_ROOM, map = m->openfw_end - MAP_ROOM, db = dmr_iddb_end(), end;
	if (db > lo)
		lo = db;
	lo = (lo + STORAGE_SECTOR - 1u) / STORAGE_SECTOR * STORAGE_SECTOR;
	if (map_end(map, &end)) {
		end = (end + STORAGE_SECTOR - 1u) / STORAGE_SECTOR * STORAGE_SECTOR;
		area_at[0] = lo < map ? lo : map;
		area_at[1] = map;
		area_at[2] = end;
		area_at[3] = m->record_end;
	} else {
		area_at[0] = lo < m->record_end ? lo : m->record_end;
		area_at[1] = m->record_end;
		area_at[2] = area_at[3] = 0;
	}
#if CONFIG_SSTV
	uint32_t low = sstv_store_low();	// the pictures have the end of it
	for (uint8_t i = 0; i < 4; i++)
		if (area_at[i] > low)
			area_at[i] = low;
#endif
	callrec_area(area_at[0], area_at[1], area_at[2], area_at[3]);
}

void radio_rec_area(uint32_t at[4]) { memcpy(at, area_at, sizeof area_at); }

static bool computer_writes(void)
{
	bool w = false;
#if CONFIG_CPS_FAST
	w |= cps_fast_writing();
#endif
#if CONFIG_CPS_OPENFW
	w |= cps_openfw_programming(hal_millis());
#endif
	return w;
}

static void play_poll(void)
{
	uint8_t w = LOAD(ask.want);
	if (w != ask.done) {
		if (LOAD(play.state) != RADIO_REC_IDLE) {
			play.stop = true;		// another one: the next poll starts it
			return;
		}
		ask.done = w;
		callrec_ref_t r = ask.ref;
		callrec_info_t i = ask.info;
		if (ask.last) {
			memset(&r, 0, sizeof r);
			if (!callrec_prev(&r, &i)) {
				why(RADIO_REC_WHY_EMPTY);
				return;
			}
		}
		play.ref = r;
		play.info = i;
		play.next = play.at = 0;
		play.head = play.tail = 0;
		play.all = play.stop = false;
		STORE(play.state, RADIO_REC_LOADING);
	}
	if (LOAD(play.state) == RADIO_REC_IDLE || play.all)
		return;
	uint8_t h = play.head;
	uint8_t room;
	while ((room = (uint8_t)(RING - (uint8_t)(h - LOAD(play.tail)))) != 0) {
		uint8_t to_end = (uint8_t)(RING - h % RING);
		uint8_t n = callrec_read(&play.ref, play.info.codec, play.next, play.ring[h % RING], room < to_end ? room : to_end);
		if (n == 0) {
			STORE(play.all, true);
			return;
		}
		play.next = (uint16_t)(play.next + n);
		h = (uint8_t)(h + n);
		STORE(play.head, h);
	}
}

// A contact of this talk group and mode (codeplug_contact_mode), or of any mode, is marked to be recorded
static bool chosen(uint32_t tg, uint8_t m)
{
#if CONFIG_DMR
	uint16_t n[SAME];
	uint8_t same = codeplug_contacts_same(tg, true, n, SAME);
	for (uint8_t i = 0; i < same; i++) {
		if (codeplug_contact_record(n[i])) {
			uint8_t of = codeplug_contact_mode(n[i]);
			if (of == 0 || of == m)
				return true;
		}
	}
#else
	(void)tg, (void)m;	// the contacts are DMR's: a build without it has none to mark
#endif
	return false;
}

void radio_rec_poll(uint32_t now)
{
	if (board.flash == NULL || board.flash->map == NULL || board.flash->map->record_end == 0 || !storage_ready())
		return;
	clock_poll(now);
	uint8_t seq = LOAD(look.seq);
	uint32_t tg = LOAD(look.want);
	if (tg != 0 && look.done != seq) {
		bool p25 = live.p25;
#if CONFIG_P25_TRUNK
		look.prio = p25 && chan.system != 0xFF ? p25_sys_prio_any((uint16_t)tg) : 0;
#endif
		look.pick = mode == RADIO_REC_PICK && chosen(tg, p25 ? 3u : 1u);
		STORE(look.done, seq);		// of a call that is over by now: not this one's
	}
#if CONFIG_FM_RECORD
	uint8_t percent = LOAD(share.want);
	if (percent != share.seen) {
		share.seen = percent;
		share.ms = now;
	}
	if (percent != share.used && (!area_known || now - share.ms >= SHARE_MS)) {
		// Not at every step of the setting: the space that changes sides loses what is recorded there
		share.used = percent;
		callrec_share(percent);
		area_known = false;
	}
#endif
	bool hold = computer_writes();
	if (!hold && (!area_known || held || area_serial != codeplug_serial())) {
		area_known = true;
		area_serial = codeplug_serial();
		area();
	}
	held = hold;
	callrec_poll(hold);
	while (fresh.tail != LOAD(fresh.head)) {
		callhist_put(&fresh.i[fresh.tail % NEW_CALLS]);
		STORE(fresh.tail, (uint8_t)(fresh.tail + 1u));
	}
	if (!live.on)
		callhist_poll();
#if CONFIG_ALERTS
	alertlog_poll(live.on);
#endif
#if CONFIG_HEARD_LISTS
	if (!live.on)
		heardlog_poll();
#endif
#if CONFIG_TRACE_LOG
	tracelog_poll(live.on, radio_rec_time(now), now);
#endif
	play_poll();
}

void radio_rec_flush(void)
{
	callrec_flush();
	while (fresh.tail != LOAD(fresh.head)) {
		callhist_put(&fresh.i[fresh.tail % NEW_CALLS]);
		STORE(fresh.tail, (uint8_t)(fresh.tail + 1u));
	}
#if CONFIG_ALERTS
	alertlog_poll(false);
#endif
}

// --- Any task ---

void radio_rec_view(radio_rec_view_t *v)
{
	*v = (radio_rec_view_t){ .state = LOAD(play.state), .why = play.why, .serial = play.serial, .at = play.at, .ref = play.ref,
				 .info = play.info };
}

bool radio_rec_playing(void) { return LOAD(play.state) != RADIO_REC_IDLE; }

void radio_rec_play(const callrec_ref_t *r, const callrec_info_t *i)
{
	ask.last = false;
	ask.ref = *r;
	ask.info = *i;
	STORE(ask.want, (uint8_t)(ask.want + 1u));
}

void radio_rec_play_last(void)
{
	ask.last = true;
	STORE(ask.want, (uint8_t)(ask.want + 1u));
}

void radio_rec_stop(void)
{
	if (LOAD(play.state) != RADIO_REC_IDLE)
		play.stop = true;
}
#endif
