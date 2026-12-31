// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 lyra XE1POC (changes)
// P25 conventional on a channel, the radio core's side (radio_p25.h)
#include "config.h"
#if CONFIG_P25	// the whole file
#include <stddef.h>
#include <string.h>
#include "board.h"
#if CONFIG_SSTV
#include "radio/radio_sstv.h"
#endif
#include "radio/radio_p25.h"
#include "p25/p25_codeplug.h"
#include "codeplug/codeplug_modes.h"
#include "radio/radio_bands.h"
#if CONFIG_AIR_AES
#include "codeplug/codeplug_tag.h"
#include "codeplug/codeplug_records.h"
#include "codeplug/codeplug_kv.h"
#include "crypto/air_nonce.h"
#include "hal_time.h"
#endif
#if CONFIG_IMBE
#include "p25/p25Voice.h"
#endif
#if CONFIG_CALL_RECORD
#include "radio/radio_rec.h"
#endif
#if CONFIG_P25_TRUNK
#include "hal_time.h"
#include "p25/p25_follow.h"
#include "p25/p25_sites.h"
#include "p25/p25_sys_edit.h"
#include "codeplug/codeplug_tag.h"
#include "codeplug/codeplug_records.h"
#include "codeplug/codeplug_kv.h"

#if CONFIG_P25_PHASE2
#define P25_P2_RX	1
#include "p25/p25p2_rx.h"
#include "radio/voice_play.h"
#include "dmr/ambe/ambeVoice.h"

// The receiver on the slot followed, in the voice path's memory (the Phase 1 engine and voice path are stopped). Its
// hooks run in the provider's task and leave the follower's news for the radio task
typedef struct {
	air_session_t session;
	p25p2_rx_t rx;
	uint8_t frame[(P25P2_BURST_SYMS + 3) / 4];
	volatile uint32_t src, dst;
	volatile uint8_t ends;		// calls the channel ended (END_PTT, IDLE, HANGTIME)
	volatile uint8_t why;		// p25p2_why_t
	volatile bool active, enc, unit;
	bool tried, begun;		// voice_play_begin was called, and took the call (provider's task)
	bool known;			// the call says whether it is encrypted: no voice plays before
	bool clear;			// ... its grant did, and said no: of its first talker only
	uint16_t voice_seen;		// the radio task's
	uint8_t ends_seen;
	uint16_t pdus_seen;
	bool enc_seen;
	// The Phase 1 engine's set-up, for its start after: its memory is this receiver's and the vocoder's meanwhile
	p25_engine_cfg_t cfg;
	p25_engine_hooks_t hooks;
} p25_p2_t;
#endif

// A trunked channel's follower (docs/spec/p25-trunking.md 7) and what it runs on. The provider's task hands it units
// and calls, the radio task ticks it and carries out its retunes; the two never run it at once (enter_* below)
#define P25_KEPT_SYMS	360	// three blocks with their sync, NID and status symbols (p25_blocks_syms(3))
typedef struct {
	p25_follow_t f;
	p25_follow_cfg_t cfg;
	p25_follow_cc_t cc[P25_CP_CTL_MAX];
	p25_follow_iden_t iden[P25_FOLLOW_IDENS];
	// W2WFP (w2wfp.md 26): the talk groups followed besides the channel's own: its RX group list's (nbase), then the
	// scan's (the zone's or scan list's talk group channels of this system) while it runs
	uint16_t nbase;		// scanner fork: the groups themselves are in trunk_groups (the radio's own memory)
	// Scanner fork: what the channel follows on its own (its talk group, every group or not), put back when a talk
	// group heard alone (radio_p25_trunk_solo) ends
	uint16_t base_tg;
	bool base_all;
	// The last retune the follower asked (its tune hook, from either task): want moves past done until the radio
	// task has carried it out
	volatile uint8_t want, done;
	uint8_t what;
	uint32_t hz, id;
	bool owed;			// the receiver is on the new frequency, the follower not told yet
	volatile uint8_t in_prov, in_radio;	// which task is inside the follower
	// sm00Z: a unit that came while the radio task was inside, for whoever is inside next (it can be a call's only
	// announcement). The follower reads three blocks of one at most
	volatile uint8_t kept;
	p25_rx_unit_t kept_unit;
	uint8_t kept_air[P25_KEPT_SYMS / 4];
	// The inbound burst the follower asked last (its send hook, from either task), as want / done above
	volatile uint8_t burst_want, burst_done;
	uint32_t burst_hz;
	uint8_t burst[P25_TSBK_BYTES];
	// PTT and the end of our transmission, for the follower at the radio task's next turn inside it
	bool ptt, talk_end;
	uint8_t ptt_seq, ptt_done;
#if P25_P2_RX
	uint8_t slot;			// the last retune's slot on a two-slot carrier, 0xFF none
#endif
} p25_trunk_t;
_Static_assert(P25_CP_IDEN_MAX == P25_FOLLOW_IDENS, "one identifier plan size");
_Static_assert(RADIO_P25_TRUNK_HUNT == P25_FOLLOW_HUNT && RADIO_P25_TRUNK_CONTROL == P25_FOLLOW_CONTROL &&
	       RADIO_P25_TRUNK_VOICE == P25_FOLLOW_VOICE, "the view's trunking states are the follower's");
#endif

// What runs while P25 is on: the engine and, with the decoder, the voice path's queue and decoder memory. On a
// trunked channel the follower too, and its set-up as the codeplug gives it, read before the voice path starts
#if defined(HAL_VOCODER_LEND_BYTES) && !CONFIG_CALL_RECORD
#define P25_MEM_LENT	1
#else
#define P25_MEM_LENT	0
#endif
#ifndef P25_P2_RX
#define P25_P2_RX	0
#endif
// sm00Z: YSF's decoders and modem options lie in this memory too, while P25 doesn't run. Not where the DMR vocoder lends
// it: YSF's DN voice needs the vocoder at the same time
#define YSF_IN_P25	(CONFIG_YSF && (CONFIG_CALL_RECORD || !P25_MEM_LENT))
#if P25_P2_RX && (!CONFIG_CALL_RECORD || !CONFIG_IMBE || CONFIG_AIR_AES)
#error "Phase 2 voice needs P25's memory to be its own (CONFIG_CALL_RECORD) and no AES engine"
#endif
#if P25_P2_RX
// On a Phase 2 voice channel the slot's receiver takes the engine's and the voice path's place (both stopped)
typedef struct {
	union {
#if YSF_IN_P25
		ysf_fec_work_t ysf_work;	// (radio_p25_ysf_mem)
#endif
		struct {
			p25_engine_t eng;
			union {
				p25_voice_mem_t voice;
				p25_trunk_cfg_t load;
			};
		};
		p25_p2_t p2;
	};
	union {
#if YSF_IN_P25
		air_softmodem_adapt_t ysf_adapt;
#endif
		p25_trunk_t trunk;
	};
} p25_mem_t;
#else
typedef struct {
	union {
#if YSF_IN_P25
		ysf_fec_work_t ysf_work;	// (radio_p25_ysf_mem)
#endif
		p25_engine_t eng;
	};
#if CONFIG_AIR_AES
	uint8_t enc_key[AES256_KEY_BYTES];	// the channel's key (the engine's cfg.enc_key points here)
#endif
#if CONFIG_P25_TRUNK
	union {
#if YSF_IN_P25
		air_softmodem_adapt_t ysf_adapt;
#endif
		p25_trunk_t trunk;
	};
	union {
#if CONFIG_IMBE
		p25_voice_mem_t voice;
#endif
		p25_trunk_cfg_t load;
	};
#else
#if YSF_IN_P25
	air_softmodem_adapt_t ysf_adapt;
#endif
#if CONFIG_IMBE
	p25_voice_mem_t voice;
#endif
#endif
} p25_mem_t;
#endif

#if CONFIG_CALL_RECORD
// sm00Z: its own memory, so P25 and the DMR vocoder both work at any time: a DMR recording plays on a P25 channel
#ifdef VOICE_MEM_SECTION
__attribute__((section(VOICE_MEM_SECTION), aligned(8)))
#endif
static p25_mem_t own_mem;
#elif defined(HAL_VOCODER_LEND_BYTES)
// The platform's DMR vocoder lends its memory while P25 runs (hal_vocoder_t.lend): no copy here
_Static_assert(sizeof(p25_mem_t) <= HAL_VOCODER_LEND_BYTES, "P25 does not fit the memory the vocoder lends");
#else
static p25_mem_t own_mem;
#endif

#if CONFIG_IMBE
#define SILENCE		imbe_silence
#else
// No decoder in the build: the silence frame (pitch code 216) for what the engine sends
static const uint8_t silence_frame[P25_IMBE_BYTES] = { 0xD8 };
#define SILENCE		silence_frame
#endif

static const radio_p25_settings_t defaults = {
	.rx_nac = P25_NAC_DEFAULT, .tx_nac = P25_NAC_DEFAULT, .rx_tgid = 0, .talkaround = RADIO_P25_TA_AUTO,
	.unit_call = false, .tx_dst = 1, .unit_id = 0,
};
static radio_p25_settings_t set;
// Quick's channel-only fields. A mask, not a whole replacement block: saving one field never rewrites the others.
static radio_p25_settings_t quick;
static uint8_t quick_mask;
static p25_mem_t *mem;			// while running
static uint16_t solo_tg;	// scanner fork: the talk group heard alone (radio_p25_trunk_solo), 0 none
#if CONFIG_P25_TRUNK
// Scanner fork: the trunked channel's talk groups and priorities in the radio's own memory, not the vocoder's lent
// memory, so they can be long: the RX group list and its continuations, the scan's, and the priority lists
static uint16_t trunk_groups[RADIO_P25_TRUNK_GROUPS];
static uint16_t prio_tg[RADIO_P25_PRIO_MAX];
static uint8_t prio_lv[RADIO_P25_PRIO_MAX];
// Scanner fork: talk groups locked out until power off (every trunked channel)
static uint16_t lockout[RADIO_P25_LOCKOUT_MAX];
static uint8_t nlockout;
// sm00Z: a system's control channels past the ones p25_trunk_cfg_t holds, by frequency
static uint32_t cc_more[P25_CP_MORE_MAX];
static bool lockout_dirty;
// sm00Z: the system's sites, and whether it is kept to them (radio_p25_own_sites)
static uint8_t trunk_sites[P25_CP_SITES_MAX][2];
static volatile bool own_sites;
static volatile uint16_t reply_ms = P25_FOLLOW_REPLY_NEVER;	// sm00Z: the wait for a reply (p25_follow_cfg_t.reply_ms)
#endif
static radio_p25_stats_t stats;
static p25_call_stats_t call_base;	// the call layer's counters when the engine started (they restart with it)
static air_session_stats_t air_base;
static uint32_t rx_calls_base, tx_calls_base, filler_base;
#if CONFIG_P25_TRUNK
static bool trunk;			// the engine runs a trunked channel
static radio_p25_trunk_view_t tview;	// the radio task's copy, for any task
static uint8_t twhy;			// RADIO_P25T_WHY_* of the last PTT refused or request failed
static bool ttx;			// the follower's transmit side is on
#if P25_P2_RX
static bool p2_on;			// the Phase 2 receiver runs (mem->p2)
static p25p2_stats_t p2_total;		// its counters, kept between voice channels
#endif
#endif
#if P25_P2_RX
#define P2_ON	p2_on
#else
#define P2_ON	false
#endif

// The engine's set-up in force, kept by the slot's receiver while that runs
static const p25_engine_cfg_t *engine_cfg(const p25_mem_t *m)
{
#if P25_P2_RX
	if (p2_on)
		return &m->p2.cfg;
#endif
	return &m->eng.cfg;
}

void radio_p25_init(const hal_audio_t *audio)
{
	set = defaults;
	quick_mask = 0;
	mem = NULL;
#if CONFIG_IMBE
	p25VoiceInit(audio);
#else
	(void)audio;
#endif
}

void radio_p25_settings(radio_p25_settings_t *out)
{
	*out = set;
}

static void settings_clean(radio_p25_settings_t *s)
{
	s->rx_nac &= 0xFFFu;
	s->tx_nac &= 0xFFFu;
	s->unit_id &= 0xFFFFFFu;
	s->tx_dst &= s->unit_call ? 0xFFFFFFu : 0xFFFFu;
	if (s->talkaround > RADIO_P25_TA_OFF)
		s->talkaround = RADIO_P25_TA_AUTO;
}

void radio_p25_set_settings(const radio_p25_settings_t *s)
{
	set = *s;
	settings_clean(&set);
}

void radio_p25_set_quick(const radio_p25_settings_t *s, uint8_t mask, bool vfo)
{
	radio_p25_settings_t *to = vfo ? &set : &quick;
	if (mask & RADIO_P25_QUICK_NAC) {
		to->rx_nac = s->rx_nac;
		to->tx_nac = s->tx_nac;
	}
	if (mask & RADIO_P25_QUICK_TG) {
		to->unit_call = false;
		to->tx_dst = s->tx_dst;
	}
	settings_clean(to);
	quick_mask = vfo ? 0 : (uint8_t)(quick_mask | mask);
}

uint8_t radio_p25_quick_settings(radio_p25_settings_t *out)
{
	*out = quick;
	return quick_mask;
}

void radio_p25_clear_quick(void)
{
	quick_mask = 0;
}

// What PTT calls: talk group or unit dst
static void talk_lc(p25_lc_t *lc, bool unit, uint32_t dst)
{
	lc->lcf = unit ? P25_LCF_UNIT : P25_LCF_GROUP;
	if (unit)
		lc->dst = dst & 0xFFFFFFu;
	else
		lc->tgid = (uint16_t)dst;
}

static bool monitor;		// digital monitor: radio_p25_monitor

void radio_p25_monitor(bool on)
{
	monitor = on;
}

// Digital monitor takes the receive squelch off: any NAC, every talk group and unit call. What is sent stays
static void params_monitor(p25_engine_cfg_t *cfg)
{
	if (monitor) {
		cfg->rx_nac = P25_NAC_ANY;
		cfg->rx_tgid = 0;
	}
}

static void params_channel(const channel_t *ch, uint16_t number, uint32_t own_id, p25_engine_cfg_t *cfg);

void radio_p25_params(const channel_t *ch, uint16_t number, uint32_t own_id, p25_engine_cfg_t *cfg)
{
	params_channel(ch, number, own_id, cfg);
	params_monitor(cfg);
}

static void params_quick(p25_engine_cfg_t *cfg)
{
	if (quick_mask & RADIO_P25_QUICK_NAC) {
		cfg->rx_nac = quick.rx_nac;
		cfg->tx_nac = quick.tx_nac;
	}
	if (quick_mask & RADIO_P25_QUICK_TG)
		talk_lc(&cfg->tx_lc, false, quick.tx_dst);	// Talk to a group; the RX filter/list stays as it was
}

static void params_channel(const channel_t *ch, uint16_t number, uint32_t own_id, p25_engine_cfg_t *cfg)
{
	p25_conv_cfg_t cc;

	memset(cfg, 0, sizeof(*cfg));
	cfg->silence = SILENCE;
	if (number != 0 && p25_conv_load(number, ch, &cc)) {
		// A stored P25 channel (docs/spec/p25-codeplug.md 2). Selective: its talk group, everyone and unit calls to
		// us; a channel that calls a unit or everyone keeps only the last two
		cfg->rx_nac = cc.conv.rx_nac;
		cfg->tx_nac = cc.conv.tx_nac;
		cfg->enc_tx = cc.conv.aes || cc.conv.des;
#if CONFIG_AIR_AES
		cfg->enc_alg = cc.conv.des ? P25_ALGID_DES_OFB : P25_ALGID_AES256;
		cfg->enc_kid = cc.conv.kid;
#endif
		if (cc.conv.squelch == P25_SQUELCH_SELECTIVE)
			cfg->rx_tgid = cc.target_unit ? (uint16_t)P25_TGID_EVERYONE : (uint16_t)cc.target;
		cfg->unit_id = (ch->dmr_id == 0 && set.unit_id != 0 ? set.unit_id : cc.unit_id) & 0xFFFFFFu;
		talk_lc(&cfg->tx_lc, cc.target_unit, cc.target);
		cfg->talkaround = cc.talkaround;
		params_quick(cfg);
		return;
	}
	cfg->enc_tx = number == 0 && (ch->vfo_digital & VFO_DIG_P25_AES) != 0;
#if CONFIG_AIR_AES
	cfg->enc_alg = P25_ALGID_AES256;
	cfg->enc_kid = ch->vfo_p25_kid;
#endif
	cfg->rx_nac = set.rx_nac;
	cfg->tx_nac = set.tx_nac;
	cfg->rx_tgid = set.rx_tgid;
	cfg->unit_id = (set.unit_id != 0 ? set.unit_id : p25_radio_unit_id(own_id)) & 0xFFFFFFu;
	talk_lc(&cfg->tx_lc, set.unit_call, set.tx_dst);
	cfg->talkaround = set.talkaround == RADIO_P25_TA_ON ||
			  (set.talkaround == RADIO_P25_TA_AUTO && (ch->tx_hz == ch->rx_hz || ch->tx_hz == 0));
	params_quick(cfg);
}

// The engine's configuration as settings: what the screen, the view and the debug link show
static void cfg_settings(const p25_engine_cfg_t *c, radio_p25_settings_t *out)
{
	out->rx_nac = c->rx_nac;
	out->tx_nac = c->tx_nac;
	out->rx_tgid = c->rx_tgid;
	out->talkaround = c->talkaround ? RADIO_P25_TA_ON : RADIO_P25_TA_OFF;
	out->unit_call = c->tx_lc.lcf == P25_LCF_UNIT;
	out->tx_dst = out->unit_call ? c->tx_lc.dst : c->tx_lc.tgid;
	out->unit_id = c->unit_id;
}

bool radio_p25_in_force(radio_p25_settings_t *out)
{
	p25_mem_t *m = mem;

	if (m == NULL)
		return false;
	cfg_settings(&m->eng.cfg, out);
	return true;
}

bool radio_p25_fits(void)
{
	return board.air != NULL && (p25_engine_fit(board.air) & AIR_FIT_RX) != 0;
}

bool radio_p25_take(channel_t *ch)
{
	bool kind = ch->kind == CODEPLUG_KIND_P25;
#if CONFIG_P25_TRUNK
	kind = kind || ch->kind == CODEPLUG_KIND_P25_TRUNK;
#endif
	if (!kind || !radio_p25_fits() || radio_listen_band(ch->rx_hz))
		return false;
	ch->mode = RADIO_MODE_P25;
	ch->bw = RADIO_BW_12K5;
	return true;
}

#if CONFIG_SSTV
#define TAKEN()	radio_sstv_give()	// sm00Z: SSTV pictures are received in it meanwhile
#else
#define TAKEN()	((void)0)
#endif

static p25_mem_t *mem_get(void)
{
	TAKEN();
#if defined(HAL_VOCODER_LEND_BYTES) && !CONFIG_CALL_RECORD
	size_t len = 0;
	void *m = board.vocoder != NULL && board.vocoder->lend != NULL ? board.vocoder->lend(&len) : NULL;
	if (m == NULL || len < sizeof(p25_mem_t) || ((uintptr_t)m & 7u) != 0) {
		return NULL;
	}
	stats.mem_lent++;
	return m;
#else
	return &own_mem;
#endif
}

#if CONFIG_P25_TRUNK
// One task at a time inside the follower, without a lock: each says it is in, then looks for the other. The task that
// finds the other in leaves again: the provider's keeps that unit for the radio task to hand on (sm00Z), the radio
// task's tick waits for its next. On one core, whichever runs second sees the other's flag
static bool enter(volatile uint8_t *mine, const volatile uint8_t *other)
{
	*mine = 1;
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	if (*other) {
		*mine = 0;
		return false;
	}
	return true;
}

static void leave(volatile uint8_t *mine)
{
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	*mine = 0;
}

// Inside the guard (either task): the unit that came while it was taken
static void kept_take(p25_trunk_t *t)
{
	if (!t->kept)
		return;
	p25_follow_unit(&t->f, &t->kept_unit, hal_millis());
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	t->kept = 0;
}

// Engine hooks (provider's task): every unit and every call's fields to the follower
static void trunk_unit(const p25_rx_unit_t *u, void *ctx)
{
	p25_mem_t *m = mem;

	(void)ctx;
#if CONFIG_CALL_RECORD
	radio_rec_left();
#endif
	if (m == NULL)
		return;
	if (!enter(&m->trunk.in_prov, &m->trunk.in_radio)) {
		if (m->trunk.kept) {
			stats.trunk_skips++;
			return;
		}
		m->trunk.kept_unit = *u;
		if (u->nsyms > P25_KEPT_SYMS)
			m->trunk.kept_unit.nsyms = P25_KEPT_SYMS;
		m->trunk.kept_unit.air = m->trunk.kept_air;
		memcpy(m->trunk.kept_air, u->air, (m->trunk.kept_unit.nsyms + 3u) / 4u);
		__atomic_signal_fence(__ATOMIC_SEQ_CST);
		m->trunk.kept = 1;
		return;
	}
	kept_take(&m->trunk);
	p25_follow_unit(&m->trunk.f, u, hal_millis());
	leave(&m->trunk.in_prov);
}

static void trunk_call(const p25_call_t *c, void *ctx)
{
	p25_mem_t *m = mem;

	(void)ctx;
	if (m == NULL || !enter(&m->trunk.in_prov, &m->trunk.in_radio)) {
		stats.trunk_skips++;
		return;
	}
	p25_follow_call(&m->trunk.f, c, hal_millis());
	leave(&m->trunk.in_prov);
}

// The follower's tune hook (inside it, from either task): the request for the radio task, the frequency first
static void trunk_tune(uint32_t hz, uint8_t what, uint32_t id, void *ctx)
{
	p25_trunk_t *t = ctx;

	t->hz = hz;
	t->what = what;
	t->id = id;
#if P25_P2_RX
	t->slot = t->f.view.slot;	// set before the hook (p25_follow.h)
#endif
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	t->want++;
}

// The follower's send hook (inside it, from either task): the burst for the radio task, the block first. A burst not
// yet sent is replaced (the follower sends one block at a time)
static bool trunk_send(uint32_t hz, const uint8_t blk[P25_TSBK_BYTES], void *ctx)
{
	p25_trunk_t *t = ctx;

	memcpy(t->burst, blk, P25_TSBK_BYTES);
	t->burst_hz = hz;
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	t->burst_want++;
	return true;
}

#if CONFIG_P25_SITES
// sm00Z: the follower names a site's control channel: remembered when the radio can receive it (docs/spec/p25-sites.md)
static void trunk_site(uint32_t wacn, uint16_t sysid, uint8_t rfss, uint8_t site, uint32_t hz, int16_t dbm, bool here,
		       void *ctx)
{
	(void)ctx;
	if (!board_in_band(hz, false) || radio_listen_band(hz))
		return;
	p25_sites_note(&(p25_site_mem_t){ .wacn = wacn, .sysid = sysid, .rfss = rfss, .site = site, .hz = hz,
					  .dbm = (int8_t)(dbm < -128 ? -128 : dbm > 0 ? 0 : dbm) }, here);
}

// The hunt order with what the radio remembers. Only of a system the radio never transmits on: a control channel moved
// past the first P25_CP_CTL_MAX keeps nothing but its frequency
static void trunk_order(p25_trunk_t *t)
{
	static uint32_t known[64];
	p25_follow_cfg_t *c = &t->cfg;

	if (c->flags & P25_FOLLOW_TX)
		return;
	uint8_t n = p25_sites_list(c->wacn, c->sysid, known, sizeof known / sizeof known[0]);
	c->nmore = p25_sites_order(t->cc, c->ncc, cc_more, c->nmore, P25_CP_MORE_MAX, known, n);
}
#define TRUNK_SITE	trunk_site
#else
#define TRUNK_SITE	NULL
#endif

static bool trunk_tunes(uint32_t hz) { return board_in_band(hz, false) && !radio_listen_band(hz); }

static const p25_follow_hooks_t follow_hooks = { trunk_tune, NULL, trunk_send, TRUNK_SITE, trunk_tunes };	// no fallback yet (p25-trunking.md 7)

// The follower's configuration from the codeplug's (p25-trunking.md 6), and the engine's: the system's NAC, our unit
// ID, trunking signaling on, what PTT calls. tx: the channel allows transmitting (its tag); the system's listen only
// and a missing unit ID or talk group keep the transmit side off. rx_list: the channel's RX group list (W2WFP)
// Scanner fork: list's group contacts' talk groups appended to trunk_groups
static void groups_add(p25_trunk_t *t, uint16_t list)
{
	codeplug_list_walk_t w;
	contact_t k;
	uint16_t n;
	codeplug_list_begin(&w, list);
	while (t->nbase < RADIO_P25_TRUNK_GROUPS && (n = codeplug_list_next(&w)) != 0) {
		if (!codeplug_contact(n, &k) || k.type == CONTACT_PRIVATE || k.id == 0 || k.id > 0xFFFFu)
			continue;
		bool dup = false;
		for (uint16_t q = 0; q < t->nbase && !dup; q++)
			dup = trunk_groups[q] == (uint16_t)k.id;
		if (!dup)
			trunk_groups[t->nbase++] = (uint16_t)k.id;
	}
}

// Scanner fork: the system's talk group policy (p25-codeplug.md 3.4): priorities and lockouts. False when it has none
// The system (and codeplug serial) whose stored lockouts are in lockout[]: a change made with the key stays until
// another system is chosen or a codeplug written
static uint16_t lock_sys = 0xFFFFu;
static bool policy_load(uint8_t system, p25_follow_cfg_t *c, uint16_t *n, uint8_t *top)
{
	uint8_t body[64 + CODEPLUG_SYS_ENTRY_HDR];
	codeplug_sys_entry_t e;
	int at = -1;
	uint16_t key = (uint16_t)((system << 8) | codeplug_kv_serial());
	bool any = false, locks = key != lock_sys;
	if (locks)
		nlockout = 0;
	while (codeplug_sys_entry_next(&at, system, P25_CP_ENTRY_POLICY, &e, body, 64) >= 0) {
		uint16_t len = e.len < 64u ? e.len : 64u;
		for (uint16_t o = 0; o + 3u <= len; o += 3u) {
			uint16_t tg = (uint16_t)(body[o] | (body[o + 1] << 8));
			uint8_t f = body[o + 2];
			if (tg == 0)
				continue;
			any = true;
			uint8_t rank = f & P25_POLICY_PRIO;
			if (rank != 0 && *n < RADIO_P25_PRIO_MAX) {
				uint8_t level = (uint8_t)(4u - rank);	// rank 1 is the follower's level 3
				prio_tg[*n] = tg;
				prio_lv[(*n)++] = level;
				if (level > *top)
					*top = level;
			}
			if ((f & P25_POLICY_LOCKOUT) != 0 && locks && nlockout < RADIO_P25_LOCKOUT_MAX)
				lockout[nlockout++] = tg;
		}
	}
	lock_sys = key;
	(void)c;
	return any;
}

uint8_t radio_p25_p2_able(void);
static void trunk_params(p25_trunk_t *t, const p25_trunk_cfg_t *l, bool tx, uint16_t rx_list, p25_engine_cfg_t *cfg,
			 uint16_t number, const channel_t *ch)
{
	p25_follow_cfg_t *c = &t->cfg;

	memset(c, 0, sizeof(*c));
	// W2WFP (w2wfp.md 26): the channel's RX group list, its group contacts' talk groups (P25's are 16 bits)
	t->nbase = 0;
	char name[CODEPLUG_NAME_LEN + 1];
	if (rx_list != 0 && codeplug_list_name(rx_list, name)) {
		groups_add(t, rx_list);
		// Scanner fork: the lists the channel adds natively (p25-codeplug.md 4); without them the continuations by
		// name ("<name>+", "<name>++") of codeplugs made before
		uint8_t p[2 + 2 * P25_TCH_MORE_MAX + CODEPLUG_TAG_HEAD_MAX];
		int pn = codeplug_tag_params(number, ch, p, (uint16_t)(2 + 2 * P25_TCH_MORE_MAX));
		uint8_t more_n = pn >= 2 ? (uint8_t)(p[1] & 7u) : 0;
		if (more_n > P25_TCH_MORE_MAX)
			more_n = P25_TCH_MORE_MAX;
		if (more_n != 0) {
			for (uint8_t i = 0; i < more_n && 3 + 2 * i < pn; i++) {
				uint16_t li = (uint16_t)(p[2 + 2 * i] | (p[3 + 2 * i] << 8));
				groups_add(t, li);
			}
		} else {
			uint16_t li;
			for (uint8_t part = 0; part < 2 && (li = codeplug_listen_more(name)) != 0; part++)
				groups_add(t, li);
		}
	}
	c->groups = trunk_groups;
	c->ngroups = t->nbase;
	// Scanner fork: talk group priorities: "Priority 1" is level 3, "Priority 2" 2, "Priority 3" 1 (a talk group in
	// two lists keeps the higher). The lists are found by name, so any editor keeps them
	{
		static const char *const names[] = { "Priority 1", "Priority 2", "Priority 3" };
		contact_t k;
		uint16_t n = 0;
		uint8_t top = 0;
		bool native = policy_load(ch->system, c, &n, &top);	// the system's own policy, else the lists by name
		uint16_t lists[3] = { 0, 0, 0 };	// the first of each name, in one pass over the lists
		for (uint16_t i = 1; !native && i <= codeplug_lists_max(); i++) {
			if (!codeplug_list_name(i, name))
				continue;
			for (uint8_t lv = 0; lv < 3; lv++)
				if (lists[lv] == 0 && strcmp(name, names[lv]) == 0)
					lists[lv] = i;
		}
		for (uint8_t lv = 0; lv < 3; lv++) {
			uint8_t level = (uint8_t)(3 - lv);
			codeplug_list_walk_t w;
			uint16_t m;
			codeplug_list_begin(&w, lists[lv]);
			while (n < RADIO_P25_PRIO_MAX && (m = codeplug_list_next(&w)) != 0) {
				if (!codeplug_contact(m, &k) || k.type == CONTACT_PRIVATE || k.id == 0 || k.id > 0xFFFFu)
					continue;
				bool dup = false;
				for (uint16_t q = 0; q < n && !dup; q++)
					dup = prio_tg[q] == (uint16_t)k.id;
				if (dup)
					continue;	// listed already at a higher level
				prio_tg[n] = (uint16_t)k.id;
				prio_lv[n++] = level;
				if (level > top)
					top = level;
			}
		}
		c->prio_tg = prio_tg;
		c->prio_lv = prio_lv;
		c->nprio = n;
		c->prio_max = top;
	}
	c->lockout = lockout;	// scanner fork
	{	// scanner fork: the priority timings from the codeplug (absent: the follower's defaults)
		uint8_t tm[6];
		c->prio_window_ms = c->prio_check_ms = c->prio_look_ms = 0;
		if (codeplug_kv_get(CODEPLUG_KEY_SCAN_PRIO_TIMING, tm, sizeof tm) == (int)sizeof tm) {
			c->prio_window_ms = (uint16_t)(tm[0] | tm[1] << 8);
			c->prio_check_ms = (uint16_t)(tm[2] | tm[3] << 8);
			c->prio_look_ms = (uint16_t)(tm[4] | tm[5] << 8);
		}
	}
	c->nlockout = nlockout;
	c->wacn = l->sys.wacn;		// the codeplug's "any" values are the follower's
	c->sysid = l->sys.sysid;
	c->nac = l->sys.cc_nac;
	if (l->sys.options & P25_TSYS_SKIP_ENC)
		c->flags |= P25_FOLLOW_SKIP_ENC;
	if (l->sys.options & P25_TSYS_PLAN_ONLY)
		c->flags |= P25_FOLLOW_PLAN_ONLY;
	if (l->follow_all)
		c->flags |= P25_FOLLOW_ALL_GROUPS;
	t->base_all = l->follow_all;
	t->base_tg = l->talk_group;
	c->unit_id = (set.unit_id != 0 ? set.unit_id : l->unit_id) & 0xFFFFFFu;
	c->talk_group = l->talk_group;
	if (tx && !l->listen_only && c->unit_id != 0 && c->talk_group != 0)
		c->flags |= P25_FOLLOW_TX;
	if (l->sys.options & P25_TSYS_NO_REG)
		c->flags |= P25_FOLLOW_NO_REG;
	c->roam_dbm = l->sys.roam_dbm;	// scanner fork: roaming (0: the follower's default; positive: off)
	// Scanner build: a system the radio never transmits on is held on its system ID, the WACN checked when heard
	if (!(c->flags & P25_FOLLOW_TX))
		c->flags |= P25_FOLLOW_ID_LENIENT;
	c->ncc = l->ctl_count;
	for (uint8_t i = 0; i < l->ctl_count; i++)
		t->cc[i] = (p25_follow_cc_t){ .hz = l->ctl[i].rx_hz, .tx_hz = l->ctl[i].tx_hz, .chan = l->ctl[i].chan,
					      .site = l->ctl_site[i] };
	c->cc = t->cc;
	c->more = cc_more;
	c->nmore = c->nown = l->more_count;
	memcpy(trunk_sites, l->site, sizeof trunk_sites);
	c->sites = trunk_sites;
	c->nsites = l->nsites;
	if (own_sites)
		c->flags |= P25_FOLLOW_OWN_SITES;
#if CONFIG_P25_SITES
	uint8_t keep[2];
	p25_sys_sites(keep);
	p25_sites_enable(keep[0] != 0);
	trunk_order(t);
#endif
	c->iden_set = l->iden_set;
	for (uint8_t i = 0; i < P25_FOLLOW_IDENS; i++)
		t->iden[i] = (p25_follow_iden_t){ .base_hz = l->iden[i].base_hz, .spacing_hz = l->iden[i].spacing_hz,
						  .tx_off_hz = l->iden[i].tx_offset_hz, .slots = l->iden[i].slots,
						  .tdma = l->iden[i].type == P25_IDEN_TDMA };
	c->iden = t->iden;
	c->hold_ms = (uint32_t)l->sys.hold_s * 1000u;	// 0: no hold
	c->phase2 = radio_p25_p2_able() == RADIO_P25_P2_NONE;

	memset(cfg, 0, sizeof(*cfg));
	cfg->silence = SILENCE;
	cfg->rx_nac = cfg->tx_nac = l->sys.cc_nac;
	cfg->unit_id = c->unit_id;
	talk_lc(&cfg->tx_lc, false, l->talk_group);
	cfg->trunk = true;
	cfg->control_only = true;	// sm00Z (RadioFoundry ae342848): the follower starts by finding the control channel
}

uint8_t radio_p25_p2_able(void)
{
#if !CONFIG_P25_PHASE2
	return RADIO_P25_P2_NOT_BUILT;
#elif !P25_P2_RX
	return RADIO_P25_P2_MODEL;
#else
	if (board.air == NULL || (air_session_fit(board.air, &p25p2_air_mode) & AIR_FIT_RX) == 0)
		return RADIO_P25_P2_MODEL;
	return voice_play_can() ? RADIO_P25_P2_NONE : RADIO_P25_P2_NO_CODEC;
#endif
}

static void count(const p25_engine_view_t *ev);

#if P25_P2_RX
// ── The Phase 2 receiver's hooks (provider's task): the call's fields, its voice to the DMR side's voice path ──
static void p2_fields(p25_p2_t *p, const p25p2_call_t *c)
{
	p->src = c->have_src ? c->src : 0;
	p->dst = c->have_dst ? c->dst : 0;
	p->unit = c->have_dst && !c->group;
	p->enc = p25p2_call_encrypted(c);
	p->known = c->have_alg || c->have_svc || p->clear;
}

// The slot's talker; before the call names it the grant's, which is only the first one's (the slot is kept for replies)
static uint32_t p2_src(const p25_p2_t *p)
{
	return p->src != 0 || p->ends != 0 ? p->src : tview.v.src;
}

static radio_rec_call_t p2_rec(const p25_p2_t *p)
{
	const p25_follow_view_t *v = &tview.v;
	radio_rec_call_t r = { .rfss = v->rfss, .site = v->site, .src = p2_src(p) };

	r.unit = p->dst ? p->unit : v->unit_call;
	r.dst = p->dst ? p->dst : v->unit_call ? v->dst : v->tg;
	if (!r.unit && v->patch_sg != 0 && r.dst == v->patch_sg)
		r.dst = v->patch_tg;
	r.prio = v->prio_lv ? (uint8_t)(4u - v->prio_lv) : 0u;
	return r;
}

static void p2_play(p25_p2_t *p)
{
	if (!p->tried && p->known && !p->enc) {
		p->tried = true;
		p->begun = voice_play_begin();
	}
}

static void p2_start(const p25p2_call_t *c, void *ctx)
{
	p25_p2_t *p = ctx;

	p2_fields(p, c);
	p2_play(p);
	p->active = true;
	const radio_rec_call_t rc = p2_rec(p);
	radio_rec_resume(CALLREC_AMBE, rc.dst);
	radio_rec_note(&rc);
}

static void p2_update(const p25p2_call_t *c, void *ctx)
{
	p2_fields(ctx, c);
	const radio_rec_call_t rc = p2_rec(ctx);
	radio_rec_note(&rc);
}

static void p2_voice(const uint8_t frame[P25P2_VOICE_BYTES], uint8_t errs, void *ctx)
{
	p25_p2_t *p = ctx;

	(void)errs;	// the voice path's FEC judges the frame again
	uint8_t f[7];

	p2_play(p);
	if (p->known && !p->enc)
		radio_rec_frame(ambeVoicePack(frame, f) ? f : NULL);
	if (p->begun && !p->enc)	// (the grant may have been wrong)
		voice_play_frame(frame);
}

static void p2_end(p25p2_why_t why, void *ctx)
{
	p25_p2_t *p = ctx;

	if (trunk && mem != NULL && mem->trunk.f.plook)
		radio_rec_pause();
	else
		radio_rec_end(p->known && !p->enc);
	if (p->begun)
		voice_play_end();
	p->tried = p->begun = p->clear = false;
	p->active = false;
	// Only the channel's own word ends the follow: a lost signal is the voice-lost timer's to judge, and a new talker
	// (P25P2_WHY_NONE) holds the channel
	if (why == P25P2_WHY_END_PTT || why == P25P2_WHY_IDLE || why == P25P2_WHY_HANGTIME)
		p->ends++;
}

static void p2_why(p25p2_why_t why, void *ctx)
{
	((p25_p2_t *)ctx)->why = (uint8_t)why;
}

static const p25p2_sink_t p2_sink = { p2_start, p2_update, p2_voice, p2_end, p2_why, NULL };
static const air_session_ops_t p2_ops = { NULL, NULL, NULL };	// receive only

// Radio task: the Phase 1 engine and voice path stop for a Phase 2 voice channel (stopped already when coming from
// another: from_p2), the slot's receiver opens there with the system's identity (its scrambler's seed) as the control
// channel gave it. cfg: the engine's set-up, kept for its start after
static void p2_open(p25_mem_t *m, uint8_t slot, const p25_engine_cfg_t *cfg, bool from_p2)
{
	p25_p2_t *p = &m->p2;
	p25_engine_hooks_t hooks;
	const p25_follow_view_t *v = &tview.v;
	p25p2_sys_t sys = { v->wacn, v->sysid, v->nac };
	const p25_follow_cfg_t *c = &m->trunk.cfg;

	// sm00Z: the site says its network's number only every few seconds. A call taken before that: the numbers programmed,
	// if the system number heard is the programmed one or not heard yet. A wrong one plays nothing (the CRCs fail)
	if (sys.wacn > 0xFFFFFu && c->wacn != 0 && c->wacn <= 0xFFFFFu && c->sysid != 0 && c->sysid <= 0xFFFu &&
	    (sys.sysid > 0xFFFu || sys.sysid == c->sysid)) {
		sys.wacn = c->wacn;
		sys.sysid = c->sysid;
	}
	bool known = sys.wacn <= 0xFFFFFu && sys.sysid <= 0xFFFu && sys.nac != 0 && sys.nac != P25_NAC_ANY;

	if (from_p2) {
		hooks = p->hooks;
	} else {
		p25_engine_view_t ev;

		p25_engine_end(&m->eng);
		p25_engine_view(&m->eng, &ev);
		count(&ev);
		hooks = m->eng.hooks;
		p25VoiceEnd();
	}
	memset(p, 0, sizeof *p);	// (over the engine)
	p->cfg = *cfg;
	p->hooks = hooks;
	p25p2_rx_init(&p->rx, &p2_sink, p);
	p->rx.stats = p2_total;
	p->voice_seen = p2_total.voice;
	p->pdus_seen = p2_total.pdus;
	p25p2_rx_open(&p->rx, slot, known ? &sys : NULL);
	p->why = P25P2_WHY_NO_SIGNAL;
	p->clear = m->trunk.f.view.clear;	// (the follower's own: tview is copied after the retune)
	voice_play_open();
	p2_on = true;
	if (!air_session_open(&p->session, board.air, &p25p2_air_mode, &p->rx, p->frame, NULL, P25P2_BURST_SYMS, &p2_ops,
			      p))
		stats.begin_fails++;	// nothing heard: the follower's voice-lost timer brings it back
}

// The receiver closes (no hook after), its counts go to ours
static void p2_close(p25_mem_t *m)
{
	p25_p2_t *p = &m->p2;

	air_session_close(&p->session);
	p25p2_rx_close(&p->rx);
	stats.rx_calls += (uint16_t)(p->rx.stats.calls - p2_total.calls);
	stats.voice += (uint16_t)(p->rx.stats.voice - p2_total.voice);
	stats.voice_bad += (uint16_t)(p->rx.stats.voice_bad - p2_total.voice_bad);
	p2_total = p->rx.stats;
	voice_play_close();
	p2_on = false;
}

// After it, off a Phase 2 channel: the Phase 1 voice path and engine start again as they were (cfg: with the new
// squelch)
static void p1_again(p25_mem_t *m, const p25_engine_cfg_t *cfg)
{
	p25_engine_hooks_t h = m->p2.hooks;	// (before the voice path's memory covers it)
	p25_engine_cfg_t c = *cfg;

#if CONFIG_IMBE
	p25VoiceBegin(&m->voice, P25_VOICE_PRIME);
#endif
	if (!p25_engine_begin(&m->eng, board.air, &c, &h, NULL))
		stats.begin_fails++;
	memset(&call_base, 0, sizeof(call_base));
	memset(&air_base, 0, sizeof(air_base));
	rx_calls_base = tx_calls_base = filler_base = 0;
}

// Radio task, inside the follower: what the slot's receiver heard since the last look
static void p2_follow(p25_mem_t *m, uint32_t now)
{
	p25_p2_t *p = &m->p2;
	p25_follow_t *f = &m->trunk.f;
	uint16_t voice = *(volatile uint16_t *)&p->rx.stats.voice;	// every frame heard, encrypted ones too
	uint16_t pdus = *(volatile uint16_t *)&p->rx.stats.pdus;
	uint8_t ends = p->ends, why = p->why;

	if (voice != p->voice_seen) {
		p->voice_seen = voice;
		p25_follow_slot(f, P25_FOLLOW_SLOT_VOICE, p->src, now);
	}
	if (p->enc != p->enc_seen) {
		p->enc_seen = p->enc;
		if (p->enc)
			p25_follow_slot(f, P25_FOLLOW_SLOT_ENC, 0, now);
	}
	// An end, and each message of the quiet slot after it: the follower keeps the channel by them (RadioFoundry 34c479f2)
	bool quiet = why == P25P2_WHY_END_PTT || why == P25P2_WHY_HANGTIME || why == P25P2_WHY_IDLE;
	if (ends != p->ends_seen || (quiet && pdus != p->pdus_seen))
		p25_follow_slot(f, why == P25P2_WHY_IDLE ? P25_FOLLOW_SLOT_FREE : P25_FOLLOW_SLOT_END, 0, now);
	p->ends_seen = ends;
	p->pdus_seen = pdus;
}

// What keeps the slot silent, for the view
static uint8_t p2_reason(const p25_p2_t *p)
{
	if (p->enc || p->why == P25P2_WHY_ENCRYPTED)
		return RADIO_P25_P2_ENCRYPTED;
	if (p->why == P25P2_WHY_WEAK)
		return RADIO_P25_P2_WEAK;
	if (p->why == P25P2_WHY_NO_SEED)
		return RADIO_P25_P2_NO_SEED;
	return RADIO_P25_P2_FOLLOWING;
}
#endif

uint8_t radio_p25_p2_why(void)
{
	uint8_t why = radio_p25_p2_able();
#if P25_P2_RX
	p25_mem_t *m = mem;

	if (why == RADIO_P25_P2_NONE && p2_on && m != NULL)
		why = p2_reason(&m->p2);
#endif
	return why;
}

// Radio task: a retune the follower asked is carried out (the receiver, the engine's squelch for a group call, the
// engine told), then the follower is told and ticked. From begin and every tick
static void trunk_service(p25_mem_t *m)
{
	static const subtone_t no_tone = { TONE_NONE, 0 };
	p25_trunk_t *t = &m->trunk;

#if P25_P2_RX
	// An engine that failed to reopen after a Phase 2 call tries again, or the control channel stays unheard
	if (!p2_on && !air_session_is_open(&m->eng.session)) {
		p25_engine_cfg_t c = m->eng.cfg;
		p25_engine_hooks_t h = m->eng.hooks;

		if (p25_engine_begin(&m->eng, board.air, &c, &h, NULL))
			p25_engine_retuned(&m->eng);
	}
#endif
	if (t->done != t->want) {
		uint8_t want = t->want;

		__atomic_signal_fence(__ATOMIC_SEQ_CST);
		uint32_t hz = t->hz;
		p25_engine_cfg_t c = *engine_cfg(m);

		c.control_only = t->what == P25_FOLLOW_TUNE_CONTROL;	// sm00Z (RadioFoundry ae342848)
		c.rx_alias = t->what == P25_FOLLOW_TUNE_GROUP ? p25_follow_alias(&t->f) : 0u;	// sm00Z (d290b8a5)
		c.rx_tgid = t->what == P25_FOLLOW_TUNE_GROUP || t->what == P25_FOLLOW_TUNE_TALK ? (uint16_t)t->id : 0u;
#if P25_P2_RX
		// A call on a two-slot carrier: its slot's receiver instead of the Phase 1 engine, opened after the tune
		uint8_t slot = t->what == P25_FOLLOW_TUNE_GROUP || t->what == P25_FOLLOW_TUNE_UNIT ? t->slot : 0xFF;
		bool was_p2 = p2_on;

		if (was_p2)
			p2_close(m);
#endif
		t->done = want;
		// A frequency the radio can't receive stays untuned: the follower hears nothing there and moves on
		if (hz != 0 && board_in_band(hz, false) && !radio_listen_band(hz)) {
			board.radio->rx(hz, RADIO_BW_12K5, &no_tone);
		} else {
			stats.trunk_untuned++;
		}
		stats.trunk_retunes++;
#if P25_P2_RX
		if (slot != 0xFF) {
			p2_open(m, slot, &c, was_p2);
		} else if (was_p2) {
			p1_again(m, &c);
		} else
#endif
		{
			p25_engine_set(&m->eng, &c);
			p25_engine_retuned(&m->eng);
		}
		t->owed = true;
	}
	// The level before the guard: the RF chip's bus is slow, and a unit that comes in meanwhile would be dropped
	radio_status_t st;
	board.radio->status(&st);
	if (!enter(&t->in_radio, &t->in_prov))
		return;
	kept_take(t);	// (before the clock is read, and before the retune is told: a unit of the old frequency isn't the new one's)
	// Read inside the guard: a good block the provider takes in between can't be later than this, which the follower
	// took for a long silence and left a good control channel (RadioFoundry f7532b12)
	uint32_t now = hal_millis();

	if (t->owed) {
		t->owed = false;
		p25_follow_retuned(&t->f, now);
	}
	if (lockout_dirty) {
		lockout_dirty = false;
		p25_follow_lockout_changed(&t->f, now);	// scanner fork: a call of a talk group just locked out is left
	}
	t->cfg.reply_ms = reply_ms;
	if (((t->cfg.flags & P25_FOLLOW_OWN_SITES) != 0) != own_sites) {	// sm00Z
		t->cfg.flags ^= P25_FOLLOW_OWN_SITES;
		p25_follow_own_changed(&t->f, now);
	}
	if (t->talk_end) {
		t->talk_end = false;
		p25_follow_talk_end(&t->f, now);
	}
	if (t->ptt_done != t->ptt_seq) {
		t->ptt_done = t->ptt_seq;
		p25_follow_ptt(&t->f, t->ptt, now);
	}
#if P25_P2_RX
	if (p2_on)
		p2_follow(m, now);
#endif
	p25_follow_tick(&t->f, now);
	// Scanner fork: the level, for roaming (the follower uses it only while held on, or surveying, control channels)
	if (st.rssi_dbm < 0)
		p25_follow_rssi(&t->f, st.rssi_dbm, now);
	kept_take(t);	// (one that came since)
	leave(&t->in_radio);
	// The copy other tasks read (radio_p25_trunk_view); the provider's task may be writing the follower's view, which
	// p25_follow_view waits out
	tview.seq++;
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	p25_follow_view(&t->f, &tview.v);
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	tview.seq++;
}

void radio_p25_own_sites(bool on) { own_sites = on; }

void radio_p25_reply_wait(uint8_t wait)
{
	reply_ms = wait == RADIO_P25_REPLY_1_S ? 1000u : wait == RADIO_P25_REPLY_2_5_S ? 0u : P25_FOLLOW_REPLY_NEVER;
}

bool radio_p25_trunk_in_call(void)
{
	return trunk && tview.v.state == P25_FOLLOW_VOICE;
}

bool radio_p25_trunk_looking(void)
{
	return trunk && tview.v.looking && tview.v.state == P25_FOLLOW_CONTROL;
}

// noinline: LTO would copy it into its one caller as a load and a store per field, which costs flash
__attribute__((noinline)) void radio_p25_trunk_view(radio_p25_trunk_view_t *out)
{
	uint8_t seq;

	do {
		seq = tview.seq;
		__atomic_signal_fence(__ATOMIC_SEQ_CST);
		out->v = tview.v;
		__atomic_signal_fence(__ATOMIC_SEQ_CST);
	} while ((seq & 1u) || seq != tview.seq);
	out->seq = seq;
	out->on = trunk;
	out->retunes = stats.trunk_retunes;
	out->untuned = stats.trunk_untuned;
	out->skips = stats.trunk_skips;
	out->tx = trunk && ttx;
	out->bursts = stats.trunk_bursts;
	out->burst_refused = stats.trunk_burst_refused;
}

bool radio_p25_trunk_tx(void)
{
	return radio_p25_trunked() && ttx;
}

uint8_t radio_p25_trunk_ptt(bool down)
{
	static const uint8_t WHY[] = { RADIO_P25T_WHY_NONE, RADIO_P25T_WHY_OFF, RADIO_P25T_WHY_NO_CC, RADIO_P25T_WHY_NOT_REG };
	p25_trunk_t *t;
	uint8_t why = RADIO_P25T_WHY_OFF;

	if (!radio_p25_trunked())
		return why;
	t = &mem->trunk;
	if (down) {
		why = WHY[p25_follow_can_talk(&tview.v, t->cfg.flags)];
		twhy = why;
		if (why != RADIO_P25T_WHY_NONE)
			return why;
	}
	// The follower takes it at the radio task's next turn inside it (trunk_service)
	t->ptt = down;
	t->ptt_seq++;
	return RADIO_P25T_WHY_NONE;
}

uint8_t radio_p25_trunk_talk(uint32_t *hz)
{
	p25_trunk_t *t;

	if (!radio_p25_trunked())
		return RADIO_P25T_FAIL;
	t = &mem->trunk;
	if (t->ptt_done != t->ptt_seq)
		return RADIO_P25T_WAIT;		// PTT not yet with the follower
	switch (tview.v.req) {
	case P25_REQ_WAIT:
	case P25_REQ_QUEUED:
		return RADIO_P25T_WAIT;
	case P25_REQ_TALK:
		if (t->done != t->want || t->owed)
			return RADIO_P25T_WAIT;	// the receiver not yet on the voice channel
		*hz = tview.v.talk_hz;
		return RADIO_P25T_GO;
	case P25_REQ_DENIED:
		twhy = RADIO_P25T_WHY_DENIED;
		break;
	case P25_REQ_NO_CHAN:
		twhy = RADIO_P25T_WHY_NO_CHAN;
		break;
	case P25_REQ_TIMEOUT:
		twhy = RADIO_P25T_WHY_NO_ANSWER;
		break;
	default:
		// Not taken (the follower lost the control channel or the registration meanwhile)
		twhy = tview.v.state == P25_FOLLOW_HUNT ? RADIO_P25T_WHY_NO_CC : RADIO_P25T_WHY_NOT_REG;
		break;
	}
	return RADIO_P25T_FAIL;
}

void radio_p25_trunk_talk_end(void)
{
	if (radio_p25_trunked())
		mem->trunk.talk_end = true;
}

uint32_t radio_p25_trunk_burst_hz(void)
{
	p25_trunk_t *t;

	if (!radio_p25_trunked())
		return 0;
	t = &mem->trunk;
	return t->burst_done != t->burst_want ? t->burst_hz : 0;
}

// The NAC we send: the system's, or the one the control channel was heard on where the system's is any
static void trunk_tx_nac(p25_mem_t *m)
{
	if (m->eng.cfg.tx_nac == P25_NAC_ANY && tview.v.nac != 0 && tview.v.nac != P25_NAC_ANY) {
		p25_engine_cfg_t c = m->eng.cfg;

		c.tx_nac = tview.v.nac;
		p25_engine_set(&m->eng, &c);
	}
}

bool radio_p25_trunk_burst_start(void)
{
	p25_trunk_t *t;
	uint8_t want;

	if (!radio_p25_trunked())
		return false;
	t = &mem->trunk;
#if P25_P2_RX
	if (p2_on) {
		radio_p25_trunk_burst_drop();
		return false;
	}
#endif
	want = t->burst_want;
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	trunk_tx_nac(mem);
	bool ok = p25_engine_tx_burst(&mem->eng, t->burst);
	t->burst_done = want;
	if (ok)
		stats.trunk_bursts++;
	else
		stats.trunk_burst_refused++;
	return ok;
}

void radio_p25_trunk_burst_drop(void)
{
	if (radio_p25_trunked()) {
		mem->trunk.burst_done = mem->trunk.burst_want;
		stats.trunk_burst_refused++;
	}
}
#endif

#if CONFIG_AIR_AES
// A traffic key must match the configured algorithm, key id and size. If it is unavailable,
// the engine mutes the call on receive and refuses encrypted PTT.
static void load_key(p25_mem_t *m, p25_engine_cfg_t *cfg)
{
	uint8_t bytes = p25_cipher_key_bytes(cfg->enc_alg);

	cfg->enc_key = NULL;
	memset(m->enc_key, 0, sizeof m->enc_key);	// the nonce generator reads a full AES-sized seed
	if (cfg->enc_tx && bytes &&
	    codeplug_traffic_key(CODEPLUG_SYSTEM_NONE, cfg->enc_alg, cfg->enc_kid, m->enc_key, bytes) == bytes)
		cfg->enc_key = m->enc_key;
}

// A message indicator for an encrypted transmission that no other has had with this key (air_nonce.h)
static bool tx_mi(uint8_t mi[P25_MI_CIPHER_BYTES], void *ctx)
{
	p25_mem_t *m = mem;
	uint8_t n[AES_BLOCK_BYTES];

	(void)ctx;
	if (m == NULL || m->eng.cfg.enc_key == NULL)
		return false;
	air_nonce(m->eng.cfg.enc_key, hal_millis(), n);
	memcpy(mi, n, P25_MI_CIPHER_BYTES);
	return p25_aes_mi_valid(mi);
}
#endif

#if CONFIG_CALL_RECORD
// The engine's voice hooks, each call recorded on its way to the voice path
static const p25_engine_hooks_t *voice;

static radio_rec_call_t rec_call(const p25_call_t *c)
{
	radio_rec_call_t r = { .rfss = 0xFF, .site = 0xFF };
	if (c->have_lc) {
		r.unit = c->lc.lcf == P25_LCF_UNIT;
		r.dst = r.unit ? c->lc.dst : c->lc.tgid;
		r.src = c->lc.src;
		r.emergency = c->lc.emergency;
	}
#if CONFIG_P25_TRUNK
	if (trunk) {
		const p25_follow_view_t *v = &tview.v;
		if (r.dst == 0) {	// its link control isn't in yet: the grant's
			r.unit = v->unit_call;
			r.dst = v->unit_call ? v->dst : v->tg;
		}
		if (!r.unit && v->patch_sg != 0 && r.dst == v->patch_sg)
			r.dst = v->patch_tg;	// a patch's call is its Priority 1 member's, as shown
		r.prio = v->prio_lv ? (uint8_t)(4u - v->prio_lv) : 0u;
		r.rfss = v->rfss;
		r.site = v->site;
	}
#endif
	return r;
}

static void rec_start(const p25_call_t *c, void *ctx)
{
	const radio_rec_call_t r = rec_call(c);
	radio_rec_resume(CALLREC_IMBE, r.dst);
	radio_rec_note(&r);
	voice->rx_start(c, ctx);
}

static void rec_update(const p25_call_t *c, void *ctx)
{
	const radio_rec_call_t r = rec_call(c);
	radio_rec_note(&r);
	voice->rx_update(c, ctx);
}

static void rec_voice(const uint8_t imbe[P25_IMBE_BYTES], uint8_t errs, void *ctx)
{
	radio_rec_frame(IMBE_ERRS_REPEAT(errs) ? NULL : imbe);
	voice->rx_voice(imbe, errs, ctx);
}

static void rec_end(void *ctx)
{
#if CONFIG_P25_TRUNK
	if (trunk && mem != NULL && mem->trunk.f.plook)
		radio_rec_pause();
	else
#endif
		radio_rec_end(true);
	voice->rx_end(ctx);
}

p25_voice_mem_t *radio_p25_voice_mem(void)
{
	TAKEN();
	return mem == NULL ? &own_mem.voice : NULL;
}
#endif

#if CONFIG_YSF
bool radio_p25_ysf_mem(radio_p25_ysf_mem_t *out)
{
	TAKEN();
#if YSF_IN_P25
	*out = (radio_p25_ysf_mem_t){ &own_mem.ysf_work, &own_mem.ysf_adapt };
#else
	static ysf_fec_work_t work;
	static air_softmodem_adapt_t adapt;

	*out = (radio_p25_ysf_mem_t){ &work, &adapt };
#endif
	return mem == NULL;
}

p25_voice_mem_t *radio_p25_vw_mem(void)
{
	p25_mem_t *m = mem == NULL ? mem_get() : NULL;

	return m != NULL ? &m->voice : NULL;
}
#endif

bool radio_p25_begin(const channel_t *ch, uint16_t number, uint32_t own_id)
{
	p25_engine_cfg_t cfg;
#if CONFIG_CALL_RECORD
	p25_engine_hooks_t rh;
#endif
#if CONFIG_AIR_AES
	p25_engine_hooks_t ah;
#endif
	static const p25_engine_hooks_t no_voice;
	const p25_engine_hooks_t *hooks = &no_voice;

#if CONFIG_CALL_RECORD
	radio_rec_cancel();		// a recording may play in this memory
#endif
	radio_p25_end();
	stats.begins++;
	mem = mem_get();
	if (mem == NULL || board.air == NULL || p25_engine_fit(board.air) == 0) {
		mem = NULL;
		stats.begin_fails++;
		return false;
	}
#if CONFIG_P25_TRUNK
	p25_engine_hooks_t th;

	trunk = ch->kind == CODEPLUG_KIND_P25_TRUNK;
	if (trunk) {
		// The codeplug's set-up goes where the voice path's memory will be: read and turned into the follower's
		// before that starts
		if (!p25_trunk_load(number, ch, &mem->load, cc_more)) {
			trunk = false;
			mem = NULL;
			stats.begin_fails++;
			return false;
		}
		trunk_params(&mem->trunk, &mem->load, !ch->rx_only, ch->listen_list, &cfg, number, ch);
		ttx = (mem->trunk.cfg.flags & P25_FOLLOW_TX) != 0;
	} else
#endif
		radio_p25_params(ch, number, own_id, &cfg);
#if CONFIG_AIR_AES
	load_key(mem, &cfg);
#endif
#if CONFIG_IMBE
	p25VoiceBegin(&mem->voice, P25_VOICE_PRIME);
	hooks = p25VoiceHooks();
#if CONFIG_CALL_RECORD
	voice = hooks;
	rh = *hooks;
	rh.rx_start = rec_start;
	rh.rx_update = rec_update;
	rh.rx_voice = rec_voice;
	rh.rx_end = rec_end;
	hooks = &rh;
#endif
#endif
#if CONFIG_AIR_AES
	ah = *hooks;
	ah.tx_mi = tx_mi;
	hooks = &ah;
#endif
#if CONFIG_P25_TRUNK
	if (trunk) {
		p25_trunk_t *t = &mem->trunk;

		th = *hooks;
		th.rx_unit = trunk_unit;
		th.rx_call = trunk_call;
		hooks = &th;
		t->want = t->done = 0;
		t->burst_want = t->burst_done = 0;
		t->ptt = t->talk_end = false;
		t->ptt_seq = t->ptt_done = 0;
		twhy = RADIO_P25T_WHY_NONE;
		t->owed = false;
		t->in_prov = t->in_radio = t->kept = 0;
#if P25_P2_RX
		t->slot = 0xFF;
		p2_on = false;
#endif
		memset(&tview, 0, sizeof(tview));
		// Before the engine: its first unit may come at once. Its first tune is carried out below
		p25_follow_begin(&t->f, &t->cfg, &follow_hooks, t, hal_millis());
	}
#endif
	if (!p25_engine_begin(&mem->eng, board.air, &cfg, hooks, NULL)) {
#if CONFIG_P25_TRUNK
		if (trunk)
			p25_follow_end(&mem->trunk.f);
		trunk = false;
#endif
#if CONFIG_IMBE
		p25VoiceEnd();
#endif
		mem = NULL;
		stats.begin_fails++;
		return false;
	}
#if CONFIG_P25_TRUNK
	if (trunk)
		trunk_service(mem);
#endif
	memset(&call_base, 0, sizeof(call_base));
	memset(&air_base, 0, sizeof(air_base));
	rx_calls_base = tx_calls_base = filler_base = 0;
	return true;
}

// Scanner fork: the P25 frame headers (NIDs) the running engine has read whole (any NAC, any kind: voice, trunking signaling), live; 0 when
// it isn't running. VFO auto-detect reads it to tell P25 on the air, a control channel included, from other signals
uint32_t radio_p25_units_live(void)
{
	p25_mem_t *m = mem;
	return m != NULL ? m->eng.rx.rx.nids : 0u;
}

// The engine's counters into ours; they restart with each engine, so ours add what moved since the last look
static void count(const p25_engine_view_t *ev)
{
	const p25_call_stats_t *c = &mem->eng.rx.stats;
	const air_session_stats_t *a = &mem->eng.session.stats;

	stats.rx_calls += ev->rx_calls - rx_calls_base;
	stats.tx_calls += ev->tx_calls - tx_calls_base;
	stats.tx_filler += ev->tx_filler - filler_base;
	rx_calls_base = ev->rx_calls;
	tx_calls_base = ev->tx_calls;
	filler_base = ev->tx_filler;

	stats.units += c->units - call_base.units;
	stats.voice += c->voice - call_base.voice;
	stats.voice_bad += c->voice_bad - call_base.voice_bad;
	stats.voice_bits += c->voice_bits - call_base.voice_bits;
	stats.lc_fail += c->lc_fail - call_base.lc_fail;
	stats.es_fail += c->es_fail - call_base.es_fail;
	stats.rx_chunks += a->rx_chunks - air_base.rx_chunks;
	stats.tx_underruns += a->tx_underruns - air_base.tx_underruns;
	stats.tx_syms += a->tx_syms - air_base.tx_syms;
	call_base = *c;
	air_base = *a;
}

void radio_p25_end(void)
{
	p25_engine_view_t ev;

	if (mem == NULL) {
		return;
	}
#if CONFIG_CALL_RECORD
	radio_rec_cancel();
#endif
#if P25_P2_RX
	if (p2_on) {
		p2_close(mem);	// (the engine stopped, and was counted, when the receiver opened)
		radio_rec_end(true);
	} else
#endif
	{
		p25_engine_end(&mem->eng);	// the provider calls nothing after its close
#if CONFIG_CALL_RECORD
		radio_rec_end(true);		// a call the channel change cut off
#endif
		p25_engine_view(&mem->eng, &ev);
		count(&ev);
	}
#if CONFIG_P25_TRUNK
	if (trunk) {
		p25_follow_end(&mem->trunk.f);
		trunk = false;
		solo_tg = 0;
		tview.seq++;
		tview.v.state = P25_FOLLOW_OFF;
		tview.seq++;
	}
#endif
#if CONFIG_IMBE
	p25VoiceEnd();
#endif
	mem = NULL;			// the memory goes back (a lending vocoder rebuilds its state at its next call)
}

bool radio_p25_running(void)
{
	return mem != NULL;
}

void radio_p25_retuned(void)
{
	if (mem != NULL) {
#if P25_P2_RX
		if (p2_on) {
			air_session_retuned(&mem->p2.session);
			return;
		}
#endif
		p25_engine_retuned(&mem->eng);
	}
}

void radio_p25_apply(const channel_t *ch, uint16_t number, uint32_t own_id)
{
	p25_engine_cfg_t cfg;

	if (mem == NULL || radio_p25_trunked() || p25_engine_tx_state(&mem->eng) != AIR_TX_IDLE) {
		return;		// (a trunked channel's parameters are its system's, and the follower sets the squelch)
	}
	radio_p25_params(ch, number, own_id, &cfg);
#if CONFIG_AIR_AES
	load_key(mem, &cfg);
#endif
	p25_engine_set(&mem->eng, &cfg);
}

// What the screen shows of the parameters: the NACs and what PTT calls. Those in force while the engine runs (a
// stored channel's own), else the settings
static void settings_view(radio_p25_view_t *n)
{
	radio_p25_settings_t s = set;

	if (mem != NULL)
		cfg_settings(engine_cfg(mem), &s);
	n->rx_nac = s.rx_nac;
	n->tx_nac = s.tx_nac;
#if CONFIG_AIR_AES
	n->tx_encrypted_ready = mem != NULL && mem->eng.cfg.enc_tx && mem->eng.cfg.enc_key != NULL;
#endif
	n->talk = s.tx_dst;
	if (s.unit_call)
		n->flags |= RADIO_P25_TALK_UNIT;
}

#if CONFIG_P25_TRUNK
// sm00Z: why the follower passed a wanted call over, for PASSED_MS after it did; 0 none. The counts tell a new one from
// the last, which the follower's view keeps
#define PASSED_MS	3000u
_Static_assert(RADIO_P25_P2_NO_SEED < 8 && P25_REFUSE_NO_TUNE < 8, "both fit the view's three bits");
static uint8_t passed_over(const p25_follow_view_t *v)
{
	static uint32_t at;
	static uint16_t seen;
	static bool on;
	uint16_t n = (uint16_t)(v->enc_skip + v->no_iden + v->tdma);
	uint32_t now = hal_millis();

	if (n != seen) {
		seen = n;
		at = now;
		on = n != 0;	// (0: another channel's follower, started anew)
	} else if (on && now - at >= PASSED_MS) {
		on = false;
	}
	return on ? v->refused : 0;
}
#endif

bool radio_p25_poll(radio_p25_view_t *v)
{
	p25_engine_view_t ev;
	radio_p25_view_t n;

	if (mem == NULL) {
		n = *v;		// the last call heard stays
		n.flags = 0;
		n.tx = AIR_TX_IDLE;
		n.trunk = RADIO_P25_TRUNK_OFF;
		n.phase = n.p2 = n.refused = 0;
		settings_view(&n);
		bool changed = memcmp(&n, v, sizeof(n)) != 0;
		*v = n;
		return changed;
	}
#if CONFIG_P25_TRUNK
	if (trunk)
		trunk_service(mem);
#endif
#if CONFIG_IMBE
	p25VoicePoll();
#endif
	memset(&ev, 0, sizeof(ev));
	ev.tx = AIR_TX_IDLE;
	if (!P2_ON) {
		p25_engine_view(&mem->eng, &ev);
		count(&ev);
	}
	memset(&n, 0, sizeof(n));
	n.flags = RADIO_P25_ON;
	n.solo = solo_tg;
	if (ev.rx_active) {
		n.flags |= RADIO_P25_RX;
		if (ev.rx_played)
			n.flags |= RADIO_P25_PLAYED;
	}
	if ((ev.rx.have_alg || ev.rx_active) && ev.rx.algid != P25_ALGID_CLEAR) {
		n.flags |= RADIO_P25_ENC;
		n.enc_alg = ev.rx.algid;
	}
	if (ev.rx.late)
		n.flags |= RADIO_P25_LATE;
	bool unit = ev.rx.have_lc && ev.rx.lc.lcf == P25_LCF_UNIT;
	if (unit)
		n.flags |= RADIO_P25_UNIT;
	n.tx = ev.tx;
	n.nac = ev.rx.nac;
	n.src = ev.rx.have_lc ? ev.rx.lc.src : 0;
	n.emerg = ev.rx_active && ev.rx.have_lc && ev.rx.lc.emergency;	// sm00Z: the status LED's alert
	n.dst = unit ? ev.rx.lc.dst : ev.rx.lc.tgid;
#if CONFIG_P25_ALIAS
	// (the name, like the position, names no unit: it waits for the call's own word)
	if (ev.rx.have_lc)
		memcpy(n.alias, ev.rx.alias, sizeof n.alias);
#endif
#if CONFIG_P25_GPS
	// The word that says where names no unit: a position heard before the call named its caller waits for that. The
	// engine keeps the call's fields after its end and clears them with the next one, and so this. The range the
	// radio core worked out stays while the place is the same
	if (ev.rx.have_pos && ev.rx.have_lc) {
		n.pos_valid = true;
		n.pos_lat = ev.rx.lat;
		n.pos_lon = ev.rx.lon;
		if (v->pos_valid && v->pos_lat == n.pos_lat && v->pos_lon == n.pos_lon) {
			n.pos_range = v->pos_range;
			n.pos_dist_m = v->pos_dist_m;
			n.pos_bearing = v->pos_bearing;
		}
	}
#endif
#if P25_P2_RX
	bool heard = ev.rx_active;
	if (p2_on) {
		// The slot's call as its receiver has it, on the control channel's NAC. A field the slot hasn't given yet
		// (abbreviated messages come late): the grant's
		const p25_p2_t *p = &mem->p2;

		heard = p->active;
		if (p->active)
			n.flags |= RADIO_P25_RX | (p->begun && !p->enc ? RADIO_P25_PLAYED : 0);
		if (p->enc)
			n.flags |= RADIO_P25_ENC;
		if (p->dst ? p->unit : tview.v.unit_call)
			n.flags |= RADIO_P25_UNIT;
		n.nac = tview.v.nac;
		n.src = p2_src(p);
		n.dst = p->dst != 0 ? p->dst : tview.v.unit_call ? tview.v.dst : tview.v.tg;
	}
#else
	const bool heard = ev.rx_active;
	(void)heard;		// (read on a trunked channel)
#endif
	n.phase = 1;
#if CONFIG_P25_TRUNK
	if (trunk) {
		n.trunk = tview.v.state;
		n.phase = n.trunk == RADIO_P25_TRUNK_VOICE ? (P2_ON ? 2 : 1) : 0;	// known from the grant on
		n.refused = n.trunk == RADIO_P25_TRUNK_CONTROL ? passed_over(&tview.v) : 0;
#if P25_P2_RX
		if (p2_on)
			n.p2 = p2_reason(&mem->p2);
#endif
		if (ttx)
			n.flags |= RADIO_P25_TRUNK_TX;
		n.treg = tview.v.reg;
		n.treq = tview.v.req;
		n.rfss = tview.v.rfss;	// scanner fork: the site held, for Home
		n.site = tview.v.site;
		n.surveying = tview.v.surveying;
		n.no_site = tview.v.no_site;	// sm00Z
		n.all = mem->trunk.base_all;	// sm00Z: what the Talkgroups list shows
		n.hz = n.trunk == RADIO_P25_TRUNK_VOICE ? tview.v.voice_hz : tview.v.cc_hz;	// sm00Z: Home shows it
		n.prio = tview.v.prio_lv ? (uint8_t)(4u - tview.v.prio_lv) : 0u;	// the follower's level 3 is rank 1
		n.twhy = twhy;
		// sm00Z: between calls the NAC is the control channel's, known as soon as the follower locks (a call's own
		// NAC, when one is being decoded, stays)
		if (!heard && tview.v.nac != 0 && tview.v.nac != P25_NAC_ANY)
			n.nac = tview.v.nac;
		// On the voice channel before the call's fields are in: the grant's
		if (n.trunk == RADIO_P25_TRUNK_VOICE && !heard) {
			n.dst = tview.v.unit_call ? tview.v.dst : tview.v.tg;
			if (tview.v.unit_call)
				n.flags |= RADIO_P25_UNIT;
		}
		// sm00Z (RadioFoundry d290b8a5): a patch's call shows as its Priority 1 member, with the patch's ID
		if (n.trunk == RADIO_P25_TRUNK_VOICE && tview.v.patch_sg && (n.flags & RADIO_P25_UNIT) == 0 &&
		    n.dst == tview.v.patch_sg) {
			n.patch = tview.v.patch_sg;
			n.dst = tview.v.patch_tg;
		}
	}
#endif
	settings_view(&n);
	bool changed = memcmp(&n, v, sizeof(n)) != 0;
	*v = n;
	return changed;
}

// The voice path encodes the mic from the header on, so the first voice frames are ready when the engine asks
static void voice_tx(bool on)
{
#if CONFIG_IMBE
	p25VoiceTx(on);
#else
	(void)on;
#endif
}

// Scanner fork: one talk group heard alone on a listen-only trunked channel (the Up/Down picker), 0 the channel's own
// following again. The follower reads talk_group, the flags and the group list at each grant: the list is emptied
// before the talk group changes, and filled again after it is back. Radio task
#if CONFIG_P25_TRUNK
static void solo_restore(p25_trunk_t *t)
{
	t->cfg.talk_group = t->base_tg;
	if (t->base_all)
		t->cfg.flags |= P25_FOLLOW_ALL_GROUPS;
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	t->cfg.ngroups = t->nbase;
	solo_tg = 0;
}
#endif

bool radio_p25_trunk_solo(uint16_t tg)
{
#if CONFIG_P25_TRUNK
	if (mem == NULL || !trunk || (mem->trunk.cfg.flags & P25_FOLLOW_TX) != 0)
		return false;
	p25_trunk_t *t = &mem->trunk;
	if (tg == 0) {
		if (solo_tg != 0)
			solo_restore(t);
		return true;
	}
	t->cfg.ngroups = 0;
	t->cfg.flags &= (uint8_t)~P25_FOLLOW_ALL_GROUPS;
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	t->cfg.talk_group = tg;
	solo_tg = tg;
	return true;
#else
	(void)tg;
	return false;
#endif
}

bool radio_p25_trunk_all(bool on)
{
#if CONFIG_P25_TRUNK
	if (mem == NULL || !trunk || (mem->trunk.cfg.flags & P25_FOLLOW_TX) != 0)
		return false;
	p25_trunk_t *t = &mem->trunk;
	t->base_all = on;	// the channel's own setting again at its next load
	if (solo_tg == 0) {	// a talk group heard alone: solo_restore applies it when let go
		if (on)
			t->cfg.flags |= P25_FOLLOW_ALL_GROUPS;
		else
			t->cfg.flags &= (uint8_t)~P25_FOLLOW_ALL_GROUPS;
	}
	return true;
#else
	(void)on;
	return false;
#endif
}

uint16_t radio_p25_trunk_solo_tg(void)
{
	return solo_tg;
}

// Scanner fork: a talk group locked out, or (asked again) followed again. Radio task
bool radio_p25_lockout_toggle(uint16_t tg)
{
#if CONFIG_P25_TRUNK
	if (tg == 0)
		return false;
	bool was = false;
	for (uint8_t i = 0; i < nlockout; i++) {
		if (lockout[i] == tg) {
			lockout[i] = lockout[--nlockout];
			was = true;
			break;
		}
	}
	if (!was) {
		if (nlockout >= RADIO_P25_LOCKOUT_MAX)
			memmove(lockout, lockout + 1, sizeof lockout[0] * (RADIO_P25_LOCKOUT_MAX - 1u)), nlockout--;	// the oldest goes
		lockout[nlockout++] = tg;
	}
	if (mem != NULL && trunk) {
		p25_trunk_t *t = &mem->trunk;
		__atomic_signal_fence(__ATOMIC_SEQ_CST);
		t->cfg.nlockout = nlockout;
		lockout_dirty = true;	// the call followed now is checked at the radio task's next turn in the follower
	}
	return !was;
#else
	(void)tg;
	return false;
#endif
}

bool radio_p25_locked_out(uint16_t tg)
{
#if CONFIG_P25_TRUNK
	for (uint8_t i = 0; i < nlockout; i++)
		if (lockout[i] == tg)
			return true;
#else
	(void)tg;
#endif
	return false;
}

// W2WFP (w2wfp.md 26): the scan's talk groups, followed with the channel's own and its RX group list's; n 0 ends the
// scan. Radio task. The provider's task reads the list at a grant: the new entries go in before the count that shows them
void radio_p25_trunk_scan(const uint16_t *ids, uint8_t n, const uint16_t *tags, uint16_t mask, uint16_t tag)
{
#if CONFIG_P25_TRUNK
	if (mem == NULL || !trunk)
		return;
	p25_trunk_t *t = &mem->trunk;
	if (solo_tg != 0)
		solo_restore(t);	// scanner fork: a scan replaces a talk group heard alone
	uint16_t k = t->nbase;
	t->cfg.ngroups = k;
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	for (uint8_t i = 0; i < n && k < RADIO_P25_TRUNK_GROUPS; i++) {
		bool have = ids[i] == 0 || ids[i] == t->cfg.talk_group || (tags != NULL && (tags[i] & mask) != tag);
		for (uint16_t j = 0; j < k && !have; j++)
			have = trunk_groups[j] == ids[i];
		if (!have)
			trunk_groups[k++] = ids[i];
	}
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	t->cfg.ngroups = k;
#else
	(void)ids;
	(void)n;
	(void)tags;
	(void)mask;
	(void)tag;
#endif
}

bool radio_p25_trunked(void)
{
#if CONFIG_P25_TRUNK
	return mem != NULL && trunk;
#else
	return false;
#endif
}

bool radio_p25_tx_prepare(void)
{
	if (mem == NULL) {
		return false;
	}
#if CONFIG_P25_TRUNK
	// On a trunked channel only on the voice channel granted to us
	if (trunk) {
		if (tview.v.req != P25_REQ_TALK) {
			return false;
		}
		trunk_tx_nac(mem);
	}
#endif
	if (!radio_p25_trunked())
		air_session_tx_preamble(&mem->eng.session, 0x77, 200);
	if (!p25_engine_tx_prepare(&mem->eng)) {
		return false;
	}
#if CONFIG_IMBE
	p25VoicePause();
#endif
	return true;
}

bool radio_p25_tx_go(void)
{
	if (mem == NULL || !p25_engine_tx_go(&mem->eng))
		return false;
	if (!mem->eng.tx_ended) {	// a trunking signalling burst has no microphone stream
		voice_tx(true);
#if CONFIG_IMBE
		if (board.audio != NULL && !p25VoiceStreaming()) {
			radio_p25_tx_abort();
			return false;
		}
#endif
	}
	return true;
}

void radio_p25_tx_stop(void)
{
	if (mem != NULL) {
		voice_tx(false);	// the engine fills the LDU on air with silence
		p25_engine_tx_stop(&mem->eng);
	}
}

void radio_p25_tx_abort(void)
{
	if (mem != NULL) {
		voice_tx(false);
		p25_engine_tx_abort(&mem->eng);
	}
}

uint8_t radio_p25_tx_state(void)
{
	return mem != NULL ? (uint8_t)p25_engine_tx_state(&mem->eng) : (uint8_t)AIR_TX_IDLE;
}

void radio_p25_tx_clear(void)
{
	if (mem != NULL) {
		voice_tx(false);
		p25_engine_tx_clear(&mem->eng);
	}
}

const radio_air_ops_t radio_p25_air = {
	radio_p25_running, NULL, radio_p25_tx_prepare, radio_p25_tx_go, radio_p25_tx_stop, radio_p25_tx_abort,
	radio_p25_tx_state, radio_p25_tx_clear, NULL,
};

#if CONFIG_CALL_RECORD || !defined(HAL_VOCODER_LEND_BYTES)
void *radio_p25_idle_mem(size_t *len)
{
	TAKEN();
	*len = sizeof(own_mem);
	return mem == NULL ? &own_mem : NULL;
}
#endif

void radio_p25_stats(radio_p25_stats_t *out)
{
	*out = stats;
}

void radio_p25_reset_stats(void)
{
	memset(&stats, 0, sizeof(stats));
}

#endif	// CONFIG_P25
