// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Changes: Copyright (c) 2026 lyra XE1POC, N2UGS and The sm00Z Authors, GPL-3.0-or-later
// The P25 trunking follower (p25_follow.h, docs/spec/p25-trunking.md 4) and its transmit side (5).
#include "../config.h"
#if CONFIG_P25_TRUNK	// the whole file
#include "p25_follow.h"
#if CONFIG_TRACE_LOG
#include "../storage/tracelog.h"
#endif

#include <string.h>

// It sits in memory the caller places, with the engine; the tightest radio lends both from its vocoder
_Static_assert(sizeof(p25_follow_t) <= 848, "the trunking follower grew past its budget");	// scanner fork: 848 (upstream 480), roaming, priority, the looks at other sites and the channels left quiet

#define IDEN_VALID	0x01
#define IDEN_PROG	0x02	// programmed: never replaced off air
#define IDEN_TDMA	0x04
#define IDEN_OFF	0x08	// the transmit offset is known
#define IDEN_OFF_STEP	0x10	// ... in channel spacings, else in 250 kHz units

#define NO_OP		0xFF	// acc.pend: nothing waiting

enum { PH_DWELL, PH_IDENT, PH_BACKOFF };
// Why a voice channel is left
enum { LEAVE_TERM, LEAVE_ENC, LEAVE_OTHER, LEAVE_PROBE, LEAVE_WRONG, LEAVE_SILENT };	// LEAVE_PROBE: W2WFP, a look found no reply;
// LEAVE_WRONG: sm00Z (RadioFoundry d290b8a5), the channel carried another call than granted; LEAVE_SILENT: sm00Z, no voice came

static bool elapsed(uint32_t now, uint32_t since, uint32_t ms)
{
	return (uint32_t)(now - since) >= ms;
}

static void count(uint16_t *c)
{
	if (*c != UINT16_MAX)
		(*c)++;
}

static void count8(uint8_t *c)
{
	if (*c != UINT8_MAX)
		(*c)++;
}

#if CONFIG_TRACE_LOG
// The debugging log (docs/spec/debug-log.md)
static uint32_t trace_now;
static uint8_t trace_level(const p25_follow_t *f) { return f->rssi_have ? (uint8_t)-f->rssi_avg : 0; }

static void trace_why(const p25_follow_t *f, uint8_t kind, uint8_t why, uint16_t tg)
{
	uint8_t b[3] = { (uint8_t)tg, (uint8_t)(tg >> 8), why };
	tracelog_put(kind, trace_level(f), b, sizeof b, trace_now);
}

// A block or a packet as it came: calls every time (Motorola's 2, a patch's, too), one that goes on (Motorola's 3) every 8 s,
// what says the same all day once
static void trace_message(const p25_follow_t *f, const p25_rx_unit_t *u, const uint8_t *blk, const uint8_t *data)
{
	uint8_t b[TRACE_DATA], op = blk[data ? 7 : 0] & 0x3F, mfid = blk[data ? 2 : 1], kind = data ? TRACE_P25_PACKET : TRACE_P25_BLOCK;
	uint8_t len = data ? 18 : 12;

	memcpy(b, blk, 10);
	if (data) {
		memcpy(&b[10], data, 8);
	} else {
		b[0] &= 0x7F;	// (the unit's last block, or not)
		b[10] = (uint8_t)u->nac;
		b[11] = (uint8_t)(u->nac >> 8);
	}
	if (mfid <= 1 ? op == P25_OP_GRP_V_UPDT || op == P25_OP_GRP_V_UPDT_EXP || op == P25_OP_UU_V_UPDT : mfid == 0x90 && op == 3)
		tracelog_again(kind, trace_level(f), b, len, trace_now);
	else if (mfid <= 1 ? op <= P25_OP_UU_V_UPDT : mfid == 0x90 && op == 2)
		tracelog_put(kind, trace_level(f), b, len, trace_now);
	else	// (0x30, the slots' clock, is another one every time)
		tracelog_once(kind, trace_level(f), b, len, op == 0x30 && !data ? 2 : len, trace_now);
}

// A voice channel's units: a run of the same kind is one entry, written when another comes or the channel is left
static struct { uint32_t since; uint16_t n, nac; uint8_t duid; } trace_run;
static void trace_run_end(const p25_follow_t *f)
{
	uint8_t b[9] = { (uint8_t)trace_run.nac, (uint8_t)(trace_run.nac >> 8), (uint8_t)trace_run.n, (uint8_t)(trace_run.n >> 8), trace_run.duid };
	memcpy(&b[5], &trace_run.since, 4);
	if (trace_run.n)
		tracelog_put(TRACE_P25_UNITS, trace_level(f), b, sizeof b, trace_now);
	trace_run.n = 0;
}

static void trace_voice(const p25_follow_t *f, uint8_t duid, uint16_t nac)
{
	if (duid == P25_DUID_LDU2)
		duid = P25_DUID_LDU1;
	if (duid != trace_run.duid || nac != trace_run.nac)
		trace_run_end(f);
	trace_run.duid = duid;
	trace_run.nac = nac;
	if (trace_run.n++ == 0)
		trace_run.since = trace_now;
}
#endif

static void tune(p25_follow_t *f, uint32_t hz, uint8_t what, uint32_t id)
{
#if CONFIG_TRACE_LOG
	uint8_t b[9];
	trace_run_end(f);
	memcpy(b, &hz, 4);
	memcpy(&b[4], &id, 4);
	b[8] = f->surveying ? TRACE_TUNE_LOOK : what;
	tracelog_put(TRACE_P25_TUNE, trace_level(f), b, sizeof b, trace_now);
#endif
	f->tuning = true;
	f->acc.heard = false;
	if (f->hooks->tune)
		f->hooks->tune(hz, what, id, f->ctx);
}

// ── Identifiers and channels ──
static uint32_t chan_hz(const p25_follow_t *f, uint16_t ch)
{
	const p25_follow_iden_e *i = &f->iden[ch >> 12];

	if (!(i->flags & IDEN_VALID))
		return 0;
	return p25_chan_hz(ch, i->base_hz, i->spacing5, i->slots);
}

// The subscriber's transmit frequency for a channel whose receive frequency is rx: 0 when the offset is not known
static uint32_t chan_tx_hz(const p25_follow_t *f, uint16_t ch, uint32_t rx)
{
	const p25_follow_iden_e *i = &f->iden[ch >> 12];
	uint32_t mag = (uint32_t)(i->tx_off < 0 ? -(int32_t)i->tx_off : i->tx_off);
	uint32_t unit = (i->flags & IDEN_OFF_STEP) ? i->spacing5 * 5u : 250000u;

	if (!rx || !(i->flags & IDEN_VALID) || !(i->flags & IDEN_OFF) || !unit || mag > UINT32_MAX / unit)
		return 0;
	mag *= unit;
	if (i->tx_off < 0)
		return mag < rx ? rx - mag : 0;
	return mag <= UINT32_MAX - rx ? rx + mag : 0;
}

static void iden_learn(p25_follow_t *f, const p25_iden_air_t *a)
{
	p25_follow_iden_e *i = &f->iden[a->id & 15];
	uint32_t spacing5 = (uint32_t)a->spacing * 25u;

	if (f->cfg->flags & P25_FOLLOW_PLAN_ONLY)
		return;
	if (i->flags & IDEN_PROG) {
		// A programmed identifier without a transmit offset takes the one off air (only that)
		if (!(i->flags & IDEN_OFF)) {
			i->tx_off = a->tx_off;
			i->flags |= (uint8_t)(IDEN_OFF | (a->form == P25_OP_IDEN_UP ? 0 : IDEN_OFF_STEP));
		}
		return;
	}
	// The base is in 5 Hz steps: one past 32 bits of Hz, or none, is not a channel plan
	if (!a->base || a->base > UINT32_MAX / 5 || !spacing5)
		return;
	i->base_hz = a->base * 5u;
	i->spacing5 = (uint16_t)spacing5;
	i->slots = a->slots ? a->slots : 1;
	// The transmit offset: the general form's unit is 250 kHz, the VHF/UHF and TDMA forms' the channel spacing
	// (unconfirmed, docs/spec/p25-trunking.md 9)
	i->tx_off = a->tx_off;
	i->flags = (uint8_t)(IDEN_VALID | IDEN_OFF | (a->form == P25_OP_IDEN_UP ? 0 : IDEN_OFF_STEP) |
			     (a->tdma ? IDEN_TDMA : 0));
	f->view.idens |= (uint16_t)(1u << (a->id & 15));
}

// ── The control channel list: the programmed ones, then the ones learned off air ──
static uint16_t cc_set(const p25_follow_t *f)
{
	return (uint16_t)(f->cfg->ncc + f->cfg->nmore);
}

// sm00Z: only the system's own sites
static bool own_only(const p25_follow_t *f)
{
	return (f->cfg->flags & P25_FOLLOW_OWN_SITES) && f->cfg->nsites;
}

static bool own_site(const p25_follow_t *f, uint8_t rfss, uint8_t site)
{
	for (uint8_t i = 0; i < f->cfg->nsites; i++)
		if (f->cfg->sites[i][0] == rfss && f->cfg->sites[i][1] == site)
			return true;
	return false;
}

static uint16_t cc_count(const p25_follow_t *f)
{
	if (own_only(f))
		return (uint16_t)(f->cfg->ncc + f->cfg->nown);
	return (uint16_t)(cc_set(f) + f->nlearn);
}

static uint32_t cc_known_hz(const p25_follow_t *f, uint16_t i)
{
	if (i < f->cfg->ncc) {
		const p25_follow_cc_t *c = &f->cfg->cc[i];

		return c->hz ? c->hz : c->chan ? chan_hz(f, c->chan) : 0;
	}
	if (i < cc_set(f))
		return f->cfg->more[i - f->cfg->ncc];
	return i < cc_count(f) ? chan_hz(f, f->learn[i - cc_set(f)]) : 0;
}

static bool tunes(const p25_follow_t *f, uint32_t hz)
{
	return !f->hooks->tunes || f->hooks->tunes(hz);
}

// ... that the receiver can tune to, else 0
static uint32_t cc_hz(const p25_follow_t *f, uint16_t i)
{
	uint32_t hz = cc_known_hz(f, i);

	return hz && tunes(f, hz) ? hz : 0;
}

// The inbound frequency of control channel i: programmed, else its receive frequency plus its identifier's offset (its
// channel number programmed, learned, or the one its own broadcasts give)
static uint32_t cc_tx_hz(const p25_follow_t *f, uint16_t i)
{
	uint16_t ch = 0;

	if (i < f->cfg->ncc) {
		if (f->cfg->cc[i].tx_hz)
			return f->cfg->cc[i].tx_hz;
		ch = f->cfg->cc[i].chan;
	} else if (i >= cc_set(f) && i < cc_count(f)) {
		ch = f->learn[i - cc_set(f)];
	}
	if (!ch)
		ch = f->acc.cc_chan;
	return ch ? chan_tx_hz(f, ch, cc_hz(f, i)) : 0;
}

// sm00Z: whether candidate i's frequency is tried at another place of the pass: a system's sites reuse frequencies, and
// each is worth one try. The last good one (where a hunt begins) counts first, then the lowest
static bool cc_repeat(const p25_follow_t *f, uint16_t i, uint32_t hz)
{
	if (i == f->good)
		return false;
	if (f->good < cc_count(f) && cc_hz(f, f->good) == hz)
		return true;
	for (uint16_t k = 0; k < i; k++)
		if (cc_hz(f, k) == hz)
			return true;
	return false;
}

static void cc_learn(p25_follow_t *f, uint16_t ch)
{
	uint32_t hz = ch ? chan_hz(f, ch) : 0;

	if (!ch)
		return;
	// sm00Z: one the list has by its frequency alone is no new candidate
	for (uint16_t i = 0; hz && i < cc_count(f); i++)
		if (cc_hz(f, i) == hz)
			return;
	for (uint8_t i = 0; i < f->cfg->ncc; i++)
		if (f->cfg->cc[i].chan == ch)
			return;
	for (uint8_t i = 0; i < f->nlearn; i++)
		if (f->learn[i] == ch)
			return;
	if (f->nlearn < P25_FOLLOW_LEARN) {
		f->learn[f->nlearn++] = ch;
		f->view.learned = f->nlearn;
	}
}

// Scanner fork: the learned control channels forgotten (a new site has its own neighbors). One held now stays, first
static void learn_reset(p25_follow_t *f)
{
	uint16_t ncc = cc_set(f);
	uint16_t keep = f->view.cc >= ncc && f->view.cc < cc_count(f) ? f->learn[f->view.cc - ncc] : 0;

	f->nlearn = 0;
	f->nnear = f->near_n = 0;	// sm00Z
	f->again = P25_FOLLOW_CC_NONE;
	if (keep) {
		f->learn[f->nlearn++] = keep;
		f->view.cc = ncc;
	}
	if (f->good >= ncc)
		f->good = keep ? ncc : P25_FOLLOW_CC_NONE;
	f->view.learned = f->nlearn;
}

// sm00Z: the first candidate on a frequency, P25_FOLLOW_CC_NONE none
static uint16_t cc_find(const p25_follow_t *f, uint32_t hz)
{
	uint16_t n = cc_count(f);

	for (uint16_t i = 0; hz && i < n; i++)
		if (cc_hz(f, i) == hz)
			return i;
	return P25_FOLLOW_CC_NONE;
}

// sm00Z: a neighbor's control channel: one of the first to be looked at while its site is held
static void near_add(p25_follow_t *f, uint16_t ch)
{
	uint16_t i = ch ? cc_find(f, chan_hz(f, ch)) : P25_FOLLOW_CC_NONE;

	if (i == P25_FOLLOW_CC_NONE || f->nnear >= P25_FOLLOW_NEAR)
		return;
	for (uint8_t k = 0; k < f->nnear; k++)
		if (f->near[k] == i)
			return;
	f->near[f->nnear++] = i;
}

// sm00Z: a frequency moved to that wasn't the system's
static bool is_bad(const p25_follow_t *f, uint32_t hz)
{
	for (uint8_t k = 0; k < f->nbad; k++)
		if (f->bad[k] == hz)
			return true;
	return false;
}

// sm00Z: the candidate view.cc turned out not to be the system's: the next to try. After a move that is where it came
// from, and the candidate is left alone for a while
static uint16_t cc_after(p25_follow_t *f, uint32_t now)
{
	uint16_t to = f->ret;

	f->ret = P25_FOLLOW_CC_NONE;
	if (to >= cc_count(f))
		return (uint16_t)(f->view.cc + 1 >= cc_count(f) ? 0 : f->view.cc + 1);
	if (f->nbad == P25_FOLLOW_BAD)
		memmove(&f->bad[0], &f->bad[1], --f->nbad * sizeof f->bad[0]);
	f->bad[f->nbad++] = f->view.cc_hz;
	f->t_bad = now;
	return to;
}

// sm00Z: a site's control channel for the caller's memory (hooks.site)
static void site_note(p25_follow_t *f, uint8_t rfss, uint8_t site, uint32_t hz, bool here)
{
	uint32_t wacn = f->view.wacn <= 0xFFFFFu ? f->view.wacn : f->cfg->wacn;

	if (f->hooks->site && hz && wacn && wacn <= 0xFFFFFu && f->view.sysid <= 0xFFFu)
		f->hooks->site(wacn, f->view.sysid, rfss, site, hz, here && f->rssi_have ? f->rssi_avg : 0, here, f->ctx);
}

// ── Hunt ──
static void hunt_try(p25_follow_t *f, uint32_t now);

static void hunt_next(p25_follow_t *f, uint32_t now)
{
	uint16_t n = cc_count(f);

	f->tried++;
	if (!n)
		return;
	f->view.cc = cc_after(f, now);
	hunt_try(f, now);
}

// Tune the candidate view.cc; one with no frequency yet is passed over. A whole pass without an answer: wait on
// the last good one (or the first) a while, longer each pass, then try them all again
static void hunt_try(p25_follow_t *f, uint32_t now)
{
	uint16_t n = cc_count(f);

	f->have_id = false;
	f->t_state = now;
	while (f->tried < n) {
		uint32_t hz = cc_hz(f, f->view.cc);

		if (hz && !cc_repeat(f, f->view.cc, hz)) {
			f->phase = PH_DWELL;
			f->sv_peak = INT16_MIN;
			f->view.cc_hz = hz;
			tune(f, hz, P25_FOLLOW_TUNE_CONTROL, 0);
			return;
		}
		f->tried++;
		f->view.cc = (uint16_t)(f->view.cc + 1 >= n ? 0 : f->view.cc + 1);
	}
	if (f->quick) {	// sm00Z: the quick pass found nothing: a full one, from the same place
		f->quick = false;
		f->tried = 0;
		f->view.cc = f->good < n ? f->good : 0;
		hunt_try(f, now);
		return;
	}
	f->phase = PH_BACKOFF;
	f->view.no_site = own_only(f);	// sm00Z
	f->tried = 0;
	f->view.cc = f->good < n ? f->good : 0;
	f->view.cc_hz = n ? cc_hz(f, f->view.cc) : 0;
	if (f->view.cc_hz)
		tune(f, f->view.cc_hz, P25_FOLLOW_TUNE_CONTROL, 0);
}

static void acc_lost(p25_follow_t *f);

// ── sm00Z (RadioFoundry d290b8a5): patches and simulselects (TIA-102.AABH), receive only ──
static bool locked(const p25_follow_t *f, uint16_t tg)
{
	const p25_follow_cfg_t *c = f->cfg;

	for (uint8_t i = 0; i < c->nlockout; i++)
		if (c->lockout[i] == tg)
			return true;
	return false;
}

// A talk group's priority level as listed (0: none)
static uint8_t prio_listed(const p25_follow_t *f, uint16_t tg)
{
	const p25_follow_cfg_t *c = f->cfg;

	for (uint16_t i = 0; i < c->nprio; i++)
		if (c->prio_tg[i] == tg)
			return c->prio_lv[i];
	return 0;
}

// A talk group the channel follows (its own, its lists, or every one)
static bool listed(const p25_follow_t *f, uint16_t tg)
{
	const p25_follow_cfg_t *c = f->cfg;

	if ((c->flags & P25_FOLLOW_ALL_GROUPS) || tg == c->talk_group)
		return true;
	for (uint16_t i = 0; i < c->ngroups; i++)
		if (c->groups[i] == tg)
			return true;
	return false;
}

// A member a patch may be followed for: Priority 1, followed by the channel, not locked out (all can change while the
// patch lasts)
static bool patch_member_ok(const p25_follow_t *f, uint16_t tg)
{
	return tg && prio_listed(f, tg) == P25_FOLLOW_PATCH_P1 && listed(f, tg) && !locked(f, tg);
}

// The patch of supergroup sg whose member may be followed, or NULL
static const p25_follow_patch_t *patch_of(const p25_follow_t *f, uint16_t sg)
{
	for (uint8_t i = 0; sg && i < P25_FOLLOW_PATCHES; i++)
		if (f->patch[i].sg == sg)
			return patch_member_ok(f, f->patch[i].member) ? &f->patch[i] : NULL;
	return NULL;
}

static void patch_drop(p25_follow_t *f, p25_follow_patch_t *p)
{
	if (f->hold_tg && f->hold_tg == p->sg)
		f->hold_tg = 0;
	memset(p, 0, sizeof *p);
}

static void patch_clear(p25_follow_t *f)
{
	for (uint8_t i = 0; i < P25_FOLLOW_PATCHES; i++)
		patch_drop(f, &f->patch[i]);
}

// Supergroup sg announced for member (opts as p25_follow_patch_t's): kept, renewed, or (all in use) in place of the
// oldest
static void patch_set(p25_follow_t *f, uint16_t sg, uint16_t member, uint8_t opts, uint32_t now)
{
	p25_follow_patch_t *p = NULL;

	for (uint8_t i = 0; i < P25_FOLLOW_PATCHES && !p; i++)
		if (f->patch[i].sg == sg)
			p = &f->patch[i];
	for (uint8_t i = 0; i < P25_FOLLOW_PATCHES && !p; i++)
		if (!f->patch[i].sg)
			p = &f->patch[i];
	if (!p) {
		p = &f->patch[0];
		for (uint8_t i = 1; i < P25_FOLLOW_PATCHES; i++)
			if ((int32_t)(f->patch[i].t - p->t) < 0)
				p = &f->patch[i];
		patch_drop(f, p);
	}
	if (p->sg != sg || !patch_member_ok(f, p->member))
		p->member = member;
	p->sg = sg;
	p->opts = opts;
	p->t = now;
}

static void hunt_start(p25_follow_t *f, uint32_t now)
{
	memset(f->quiet, 0, sizeof f->quiet);	// (another site's channel numbers are other channels)
	patch_clear(f);	// sm00Z: patches are the system's
	f->pend = false;	// scanner fork: priority
	f->plook = false;
	acc_lost(f);
	f->view.state = P25_FOLLOW_HUNT;
	count(&f->view.hunts);
	f->view.no_site = false;
	f->t_nocc = now;
	f->tried = 0;
	f->quick = cc_count(f) > P25_FOLLOW_QUICK_MIN;
	f->backoff = P25_FOLLOW_BACKOFF_MS;
	f->view.cc = f->good < cc_count(f) ? f->good : 0;
	hunt_try(f, now);
}

static void accept(p25_follow_t *f, uint16_t nac, uint32_t now)
{
	f->rssi_have = false;	// scanner fork: a new control channel's level is measured afresh
	f->again = P25_FOLLOW_CC_NONE;	// sm00Z
	f->t_look = f->t_lost = now;
	if (f->view.cc_hz == f->lost_hz)
		f->lost_hz = 0;		// back where it was
	f->t_weak = 0;
	f->view.state = P25_FOLLOW_CONTROL;
	f->view.no_site = false;
	f->view.nac = nac;
	f->view.fallback = false;
	f->good = f->view.cc;
	f->t_good = now;
	f->acc.t_cc = now;
	f->acc.heard = true;
	if (f->view.reg == P25_REG_NO_TX)
		f->view.reg = P25_REG_IDLE;	// this one may have an inbound frequency
}

static void plook_block(p25_follow_t *f, const uint8_t blk[P25_TSBK_BYTES], uint32_t now);

// ── Scanner fork: roaming ──
static bool roam_on(const p25_follow_cfg_t *c)
{
	return c->roam_dbm <= 0 && !(c->flags & P25_FOLLOW_TX);
}

// Away from the held one to a stronger: hunt from it (its identity is checked as any candidate's); the old one stays a
// candidate, and the first to be tried when the new one isn't the system
static void roam_to(p25_follow_t *f, uint16_t i, uint32_t now)
{
	count(&f->view.roams);
	f->rssi_have = false;
	f->ret = f->sv_home;
	f->good = i;
	hunt_start(f, now);
}

static void survey_home(p25_follow_t *f, uint32_t now)
{
	f->view.cc = f->sv_home;
	f->view.cc_hz = cc_hz(f, f->sv_home);
	f->t_good = now;
	f->t_state = now;	// (the level settles again)
	tune(f, f->view.cc_hz, P25_FOLLOW_TUNE_CONTROL, 0);
}

static void look_end(p25_follow_t *f, uint32_t now);

static void survey_end(p25_follow_t *f, uint32_t now)
{
	f->surveying = false;
	f->view.surveying = false;
	f->t_look = now;
	f->t_roam = now | 1u;
	f->t_weak = 0;
	if (f->sv_best != P25_FOLLOW_CC_NONE) {
		f->roam_gap = P25_FOLLOW_ROAM_GAP_MS;
		f->sv_first = false;
		roam_to(f, f->sv_best, now);
		return;
	}
	if (f->sv_first) {	// sm00Z: the one after begin doesn't put off the next: that is for a weak site
		f->sv_first = false;
		f->t_roam = 0;
		survey_home(f, now);
		return;
	}
	// Back to the one held; a fringe area where nothing is better is looked at less and less often
	f->roam_gap = f->roam_gap ? f->roam_gap * 2 : P25_FOLLOW_ROAM_GAP_MS * 2;
	if (f->roam_gap > P25_FOLLOW_ROAM_GAP_MAX)
		f->roam_gap = P25_FOLLOW_ROAM_GAP_MAX;
	survey_home(f, now);
}

// The next candidate to look at: not the one held, one with a frequency, not the held one's frequency
static void survey_next(p25_follow_t *f, uint32_t now)
{
	uint16_t n = cc_count(f);
	uint32_t home = cc_hz(f, f->sv_home);

	for (uint16_t k = 0; k < n && f->sv_n < P25_FOLLOW_ROAM_MAX; k++) {
		uint16_t i = (uint16_t)(f->sv_next % n);
		uint32_t hz = cc_hz(f, i);

		f->sv_next = (uint16_t)(i + 1);
		if (i == f->sv_home || !hz || hz == home || cc_repeat(f, i, hz) || is_bad(f, hz))
			continue;
		f->sv_n++;
		f->sv_cur = i;
		f->sv_peak = INT16_MIN;
		f->t_state = now;
		f->view.cc_hz = hz;
		tune(f, hz, P25_FOLLOW_TUNE_CONTROL, 0);
		return;
	}
	survey_end(f, now);
}

static void survey_start(p25_follow_t *f, uint32_t now)
{
	f->pend = false;	// priority: a call held back is dropped with the control channel left
	count(&f->view.surveys);
	f->surveying = true;
	f->view.surveying = true;
	f->sv_home = f->view.cc;
	f->sv_n = 0;
	f->sv_best = P25_FOLLOW_CC_NONE;
	f->sv_best_dbm = (int16_t)(f->rssi_avg + P25_FOLLOW_ROAM_MARGIN);
	survey_next(f, now);
}

// ── sm00Z: one look at another candidate while a control channel is held (P25_FOLLOW_LOOK_MS) ──
static bool look_ok(const p25_follow_t *f, uint16_t i)
{
	uint32_t hz = i < cc_count(f) ? cc_hz(f, i) : 0;

	return hz && hz != f->view.cc_hz && !is_bad(f, hz);
}

// Whose turn it is, P25_FOLLOW_CC_NONE nobody's: a better one a second time, the one lost, then the site's neighbors,
// with every fourth look (every one without neighbors) at the next of the whole list
static uint16_t look_pick(p25_follow_t *f, uint32_t now)
{
	uint16_t n = cc_count(f);

	if (f->again != P25_FOLLOW_CC_NONE)
		return f->again;
	if (f->lost_hz && elapsed(now, f->t_lost, f->lost_gap)) {
		uint16_t i = cc_find(f, f->lost_hz);

		f->t_lost = now;
		f->lost_gap = f->lost_gap * 2 > P25_FOLLOW_LOST_MAX ? P25_FOLLOW_LOST_MAX : f->lost_gap * 2;
		if (f->lost_n < UINT8_MAX)
			f->lost_n++;
		if (look_ok(f, i))
			return i;
	}
	if (!elapsed(now, f->t_look, f->rssi_avg >= P25_FOLLOW_LOOK_GOOD_DBM ? P25_FOLLOW_LOOK_GOOD_MS : P25_FOLLOW_LOOK_MS))
		return P25_FOLLOW_CC_NONE;
	f->t_look = now;
	if (++f->look_n % 4u) {
		for (uint8_t k = 0; k < f->nnear; k++) {
			uint16_t i = f->near[f->near_n++ % f->nnear];

			if (look_ok(f, i))
				return i;
		}
	}
	for (uint16_t k = 0; k < n; k++) {
		uint16_t i = (uint16_t)(f->sweep % n);

		f->sweep = (uint16_t)(i + 1);
		if (look_ok(f, i) && !cc_repeat(f, i, cc_hz(f, i)))
			return i;
	}
	return P25_FOLLOW_CC_NONE;
}

static void look_start(p25_follow_t *f, uint32_t now)
{
	if (f->nbad && elapsed(now, f->t_bad, P25_FOLLOW_BAD_MS))
		f->nbad = 0;
	if (f->pend || !elapsed(now, f->t_state, P25_FOLLOW_LOOK_QUIET_MS) || elapsed(now, f->t_good, P25_FOLLOW_LOOK_HEARD_MS))
		return;
	uint16_t i = look_pick(f, now);
	if (i == P25_FOLLOW_CC_NONE)
		return;
	count(&f->view.looks);
	f->view.looking = true;
	f->surveying = f->look = true;	// (not in the view: Home stays as it is)
	f->sv_home = f->view.cc;
	f->sv_cur = i;
	f->sv_peak = INT16_MIN;
	f->t_state = now;
	tune(f, cc_hz(f, i), P25_FOLLOW_TUNE_CONTROL, 0);
}

static void look_end(p25_follow_t *f, uint32_t now)
{
	bool better = f->sv_peak != INT16_MIN && f->sv_peak > f->rssi_avg + P25_FOLLOW_ROAM_MARGIN;
	bool twice = better && f->again == f->sv_cur;

	f->surveying = f->look = false;
	f->t_look = now;
	f->again = better && !twice ? f->sv_cur : P25_FOLLOW_CC_NONE;
	if (twice)
		roam_to(f, f->sv_cur, now);
	else
		survey_home(f, now);
}

// A candidate looked at long enough: the strongest so far kept
static void survey_tick(p25_follow_t *f, uint32_t now)
{
	if (!elapsed(now, f->t_state, P25_FOLLOW_ROAM_LOOK_MS))
		return;
	if (f->look) {
		look_end(f, now);
		return;
	}
	if (f->sv_peak != INT16_MIN && f->sv_peak > f->sv_best_dbm) {
		f->sv_best_dbm = f->sv_peak;
		f->sv_best = f->sv_cur;
	}
	survey_next(f, now);
}

static bool any_wacn(const p25_follow_cfg_t *c) { return c->wacn == 0 || c->wacn > 0xFFFFFu; } // 0 hears any
static bool any_sysid(const p25_follow_cfg_t *c) { return c->sysid == 0 || c->sysid > 0xFFFu; } // 0 hears any

// ── Following ──
static uint32_t reply_ms(const p25_follow_t *f);

static bool group_wanted(const p25_follow_t *f, uint16_t tg, uint32_t now)
{
	const p25_follow_cfg_t *c = f->cfg;

	if (!tg)
		return false;
	if (locked(f, tg))	// scanner fork: locked out
		return false;
	// sm00Z: a patch of a Priority 1 talk group is followed as that talk group (its hold too)
	const p25_follow_patch_t *p = patch_of(f, tg), *h;
	if (f->hold_tg && c->hold_ms && !elapsed(now, f->t_hold, c->hold_ms))
		return tg == f->hold_tg || (p && p->member == f->hold_tg) ||
		       ((h = patch_of(f, f->hold_tg)) != NULL && h->member == tg);
	return p || listed(f, tg);
}

// Scanner fork: an emergency call followed: counted once (from its grant when followed, else from its link control)
static void emerg_note(p25_follow_t *f, uint16_t tg, uint32_t src)
{
	f->view.emerg_serial++;
	if (f->view.emerg_serial == 0)
		f->view.emerg_serial = 1;
	f->view.emerg_tg = tg;
	f->view.emerg_src = src;
}

// sm00Z: an emergency announced that the radio doesn't follow
static void emerg_other(p25_follow_t *f, uint16_t tg, uint32_t src, bool emergency)
{
#if CONFIG_ALERTS
	if (!emergency)
		return;
	f->view.other_serial++;
	f->view.other_tg = tg;
	f->view.other_src = src;
#else
	(void)f;
	(void)tg;
	(void)src;
	(void)emergency;
#endif
}

// Scanner fork: a talk group's priority level (0: none)
// sm00Z: a patch of a Priority 1 talk group is Priority 1
static uint8_t prio_of(const p25_follow_t *f, uint16_t tg)
{
	uint8_t lv = prio_listed(f, tg);

	return lv ? lv : patch_of(f, tg) ? P25_FOLLOW_PATCH_P1 : 0;
}

// The channel and group among those left with nobody talking, not long ago; -1 none
static int8_t quiet_find(const p25_follow_t *f, uint16_t ch, uint16_t tg, uint32_t now)
{
	for (int8_t k = 0; k < 4; k++)
		if (f->quiet[k].tg == tg && f->quiet[k].ch == ch && !elapsed(now, f->quiet[k].t, P25_FOLLOW_SILENT_MS))
			return k;
	return -1;
}

// empty: no voice was found there. held: the site keeps the channel for nobody. A reply on it may not be announced, so
// the first looks come quickly; after QUIET_QUICK of them, or after a wait for the reply, one every REJOIN, so the
// control channel (the other calls) is heard meanwhile
#define QUIET_HELD	0x80u	// quiet[].n: held, with the looks since in the other bits
#define QUIET_QUICK	10u
static void quiet_put(p25_follow_t *f, uint32_t now, bool empty, bool held)
{
	int8_t k = quiet_find(f, f->left_ch, f->view.tg, now);
	uint8_t n = k >= 0 && empty ? f->quiet[k].n & 0x7Fu : 0;

	if (k < 0) {
		k = 0;
		for (int8_t j = 1; j < 4; j++)
			if (!f->quiet[j].tg || (f->quiet[k].tg && now - f->quiet[j].t > now - f->quiet[k].t))
				k = j;
	}
	f->quiet[k].ch = f->left_ch;
	f->quiet[k].tg = f->view.tg;
	f->quiet[k].src = f->view.src;
	f->quiet[k].t = now;
	f->quiet[k].heard = now;
	if (empty)	// a look, or a call taken as new whose voice never came: that count starts over
		n = !f->probe ? 1 : n < 0x7Fu ? (uint8_t)(n + 1) : n;
	if (held && f->tdu_wait) {	// the wait for the reply stands for the quick looks it took the time of
		uint32_t past = (now - f->t_left) / (P25_FOLLOW_HANG_MS / QUIET_QUICK);

		n = past < QUIET_QUICK ? (uint8_t)past : QUIET_QUICK;
	}
	f->quiet[k].n = held ? (uint8_t)(QUIET_HELD | n) : n;
}

static void refuse(p25_follow_t *f, uint8_t why, uint16_t tg)
{
#if CONFIG_TRACE_LOG
	if (f->view.refused != why || f->view.refused_tg != tg)	// (its grant is repeated twice a second)
		trace_why(f, TRACE_P25_REFUSE, why, tg);
#endif
	f->view.refused = why;
	f->view.refused_tg = tg;
}

// One grant (a group's or a unit to unit call's) on channel ch: followed if wanted and playable. True if followed
static bool consider(p25_follow_t *f, uint8_t op, bool unit, uint16_t ch, uint16_t tg, uint32_t dst, uint32_t src,
		     bool has_svc, uint8_t svc, uint32_t now)
{
	const p25_follow_cfg_t *c = f->cfg;
	const p25_follow_iden_e *i = &f->iden[ch >> 12];
	bool update = op != P25_OP_GRP_V_GRANT && op != P25_OP_UU_V_GRANT;
	uint32_t hz;
	// sm00Z: only a radio that transmits has calls of its own; to a listener an ID like its own is another radio
	bool own = (c->flags & P25_FOLLOW_TX) && src && src == c->unit_id;

	if (unit) {
		if ((c->flags & P25_FOLLOW_NO_UNIT) || !c->unit_id || (dst != c->unit_id && src != c->unit_id))
			return false;
	} else if (!group_wanted(f, tg, now)) {
		emerg_other(f, tg, src, has_svc && (svc & P25_SVC_EMERGENCY));
		return false;
	} else if (own) {
		// A group call that names us as its talker is not one to listen to: the site repeating the grant of a call
		// we don't hold (its answer to our request is acc_grant's), or another unit with our identity
		return false;
	}
	// The call just left on its terminator: its updates go on a little while, and so do the grants of our own call
	// (we talked, the site repeats them). An encrypted call skipped: its grants repeated and its updates (which carry
	// no service options) are skipped for as long as they come
	// W2WFP (w2wfp.md 29): a clear call's update is the reply's too, when the site gives the reply the same channel and
	// the radio, back on the control channel late, missed its grant. Such an update gets a short look at the channel
	// (probe) instead of being skipped: voice there keeps it, nothing brings it back, the next look a little later
	bool look = false;
	// sm00Z (RadioFoundry 34c479f2): a channel the site still held after the wait for a reply: no quick looks, one every
	// REJOIN, so the control channel (the other calls) is heard meanwhile
	bool slow = f->left_silent && elapsed(now, f->t_hold, reply_ms(f));
	// sm00Z (RadioFoundry d290b8a5): a channel just found carrying another call than granted: its grants repeated
	// are not taken again for a moment either
	// (a call held back by the priority window was looked at here before the window)
	int8_t q = f->prio_go || unit || own || f->left_enc || f->left_wrong ? -1 : quiet_find(f, ch, tg, now);
	if (q >= 0 && !update && src != f->quiet[q].src)
		q = -1;		// another radio's: a reply, taken at once
	if (q >= 0) {
		// Old announcements go on without a break; after one it is a new call, the same radio's perhaps
		bool fresh = elapsed(now, f->quiet[q].heard, P25_FOLLOW_STALE_GAP_MS) &&
			     elapsed(now, f->t_state, P25_FOLLOW_STALE_GAP_MS);	// (t_state: how long this channel is listened to)

		f->quiet[q].heard = now;
		if (fresh)
			q = -1;
	}
	if (q >= 0) {
		// A channel left with nobody talking, announced again: a look, sooner at first than after some that found none
		uint8_t n = f->quiet[q].n;
		bool quick = n & QUIET_HELD ? (n & 0x7Fu) < QUIET_QUICK : n < 3;

		if (n && !elapsed(now, f->quiet[q].t, quick ? P25_FOLLOW_PROBE_GAP_MS : P25_FOLLOW_REJOIN_MS))
			return false;
		if (f->pend && f->pend_tg != tg)
			return false;
		// (the first grant after the call may be the next one of the same radio: it gets the full wait for voice)
		look = update || n;
	} else if ((update || f->left_enc || f->left_wrong || own) && ch == f->left_ch && tg == f->left_tg &&
	    !elapsed(now, f->t_left, slow ? P25_FOLLOW_SILENT_MS : P25_FOLLOW_REJOIN_MS)) {
		if (f->left_enc)
			f->t_left = now;
		if (f->left_enc || f->left_wrong || !update || own ||
		    ((slow || f->probed) && !elapsed(now, f->t_left, slow ? P25_FOLLOW_REJOIN_MS : P25_FOLLOW_PROBE_GAP_MS)))
			return false;
		if (f->pend && f->pend_tg != tg)
			return false;	// sm00Z: another call is about to be followed: a look would lose it
		look = true;
	}
	// sm00Z: a site puts the updates of a call that ended and a new call's grant in one message, in any order: the look
	// at the old channel waits until all of it is read, or the new call is lost to it
	if (look && f->in_unit && !f->old_go && f->view.state == P25_FOLLOW_CONTROL) {
		if (!f->old_kept) {
			f->old_kept = true;
			f->old.op = op;
			f->old.ch = ch;
			f->old.tg = tg;
			f->old.src = src;
			f->old.has_svc = has_svc;
			f->old.svc = svc;
		}
		return false;
	}
	// Scanner fork: priority. On the control channel a group call below the top level is held back a moment for a
	// better one; the best held is followed when the window ends (p25_follow_tick)
	bool emerg = !unit && has_svc && (svc & P25_SVC_EMERGENCY);	// scanner fork: above every priority level
	if (!unit && !emerg && c->nprio && f->view.state == P25_FOLLOW_CONTROL && !f->prio_go && !look) {
		uint8_t lv = prio_of(f, tg);
		if (lv < c->prio_max) {
			if (!f->pend || lv > f->pend_lv) {
				if (!f->pend) {
					f->t_pend = now;
					count(&f->view.prio_waits);
				}
				f->pend = true;
				f->pend_lv = lv;
				f->pend_op = op;
				f->pend_ch = ch;
				f->pend_tg = tg;
				f->pend_src = src;
				f->pend_has_svc = has_svc;
				f->pend_svc = svc;
			}
			return false;
		}
	}
	if (has_svc && (svc & P25_SVC_PROTECTED) && (c->flags & P25_FOLLOW_SKIP_ENC)) {
		count(&f->view.enc_skip);
		emerg_other(f, tg, src, emerg);
		refuse(f, P25_REFUSE_ENC, tg);
		f->left_ch = ch;
		f->left_tg = tg;
		f->left_wrong = f->left_silent = false;
		f->left_enc = true;
		f->t_left = now;
		return false;
	}
	if (!(i->flags & IDEN_VALID) || !(hz = chan_hz(f, ch))) {
		count(&f->view.no_iden);
		refuse(f, P25_REFUSE_NO_IDEN, tg);
		return false;
	}
	if ((i->flags & IDEN_TDMA) && (!c->phase2 || i->slots != 2)) {
		count(&f->view.tdma);
		refuse(f, P25_REFUSE_TDMA, tg);
		return false;
	}
	if (!tunes(f, hz)) {	// stay on the control channel: the calls to other groups are heard
		refuse(f, P25_REFUSE_NO_TUNE, tg);
		return false;
	}
	// A two-slot carrier's channel numbers count its slots: the carrier is the number over the slots (chan_hz), the
	// slot what is left
	f->view.slot = (i->flags & IDEN_TDMA) ? (uint8_t)((ch & 0xFFFu) % i->slots) : 0xFF;
	f->view.state = P25_FOLLOW_VOICE;
	f->view.voice_hz = hz;
	f->view.unit_call = unit;
	f->view.enc = has_svc && (svc & P25_SVC_PROTECTED);
	f->view.clear = has_svc && !(svc & P25_SVC_PROTECTED);
	f->view.tg = unit ? 0 : tg;
	f->view.dst = unit ? dst : 0;
	f->view.src = src;
	f->left_ch = ch;
	f->tdu_wait = false;
	f->probe = look;
	f->voice_heard = f->new_src = false;
	f->t_call = f->t_good = now;
	f->pend = false;	// scanner fork: priority
	f->plook = false;
	f->cur_lv = unit || emerg ? 0xFF : prio_of(f, tg);	// a unit call to us, or an emergency, is never left
	if (emerg)
		emerg_note(f, tg, src);
	f->view.prio_lv = unit ? 0 : f->cur_lv;
	f->t_plook = now;
	// sm00Z: a patch's call is its Priority 1 member's; a member's call during its simulselect may carry the supergroup
	const p25_follow_patch_t *pt = unit ? NULL : patch_of(f, tg);
	f->view.patch_sg = pt ? tg : 0;
	f->view.patch_tg = pt ? pt->member : 0;
	if (!pt && !unit) {
		uint16_t sg = p25_follow_alias(f);
		f->view.patch_sg = sg;
		f->view.patch_tg = sg ? tg : 0;
	}
	count(&f->view.follows);
	tune(f, hz, unit ? P25_FOLLOW_TUNE_UNIT : P25_FOLLOW_TUNE_GROUP, unit ? dst : tg);
	return true;
}

// Back to the control channel held. why: LEAVE_*; a call that ended on its terminator, or was found encrypted, is
// not joined again on its updates. held (sm00Z): the site holds the channel, for nobody
static void leave_as(p25_follow_t *f, uint8_t why, bool held, uint32_t now)
{
	bool keep = why != LEAVE_OTHER && why != LEAVE_SILENT;

#if CONFIG_TRACE_LOG
	trace_why(f, TRACE_P25_LEAVE, why, f->view.tg);
#endif

	if (!f->view.unit_call && f->view.tg && f->view.slot == 0xFF &&
	    (why == LEAVE_TERM || why == LEAVE_PROBE || why == LEAVE_SILENT))
		quiet_put(f, now, why != LEAVE_TERM, held);

	f->pend = false;	// scanner fork: priority
	f->plook = false;
	f->view.prio_lv = 0;

	f->probe = false;
	f->probed = why == LEAVE_PROBE;
	f->left_silent = held || (f->probed && f->left_silent);

	// sm00Z (RadioFoundry 34c479f2): the hold counts from the last voice: the wait for a reply was part of it. A look that
	// heard no voice holds nothing: repeated, it would keep the other groups waiting for good
	if (!f->view.unit_call && why != LEAVE_ENC && why != LEAVE_WRONG && why != LEAVE_PROBE) {
		f->hold_tg = f->view.tg;
		f->t_hold = f->tdu_wait ? f->t_left : held ? f->t_call : now;	// (held without a wait: no voice came at all)
	}
	f->tdu_wait = false;
	f->left_tg = keep ? f->view.tg : 0;
	f->left_ch = keep ? f->left_ch : 0;
	f->left_wrong = why == LEAVE_WRONG;
	f->left_enc = why == LEAVE_ENC;
	f->view.slot = 0xFF;
	f->t_left = now;
	f->view.cc = f->good;
	f->view.cc_hz = cc_hz(f, f->good);
	if (!f->view.cc_hz) {
		// Held without knowing its frequency (taken while waiting on a candidate that had none): look again
		hunt_start(f, now);
		return;
	}
	f->view.state = P25_FOLLOW_CONTROL;
	f->t_good = now;	// the control channel gets its full time to show up again
	f->t_state = now;	// sm00Z: no look at other sites right after a call: its replies are granted here
	tune(f, f->view.cc_hz, P25_FOLLOW_TUNE_CONTROL, 0);
}

static void leave(p25_follow_t *f, uint8_t why, uint32_t now)
{
	leave_as(f, why, false, now);
}

// ── sm00Z (RadioFoundry 34c479f2): between overs ──
// sm00Z: the wait for a reply as set (Settings > Listening), instead of P25_FOLLOW_HANG_MS
static uint32_t reply_ms(const p25_follow_t *f)
{
	uint16_t r = f->cfg->reply_ms;

	// (every group followed: only a simple terminator is waited on, and that is not the setting's)
	if (f->cfg->flags & P25_FOLLOW_ALL_GROUPS)
		return P25_FOLLOW_HANG_MS;
	return r == P25_FOLLOW_REPLY_NEVER ? 0 : r ? r : P25_FOLLOW_HANG_MS;
}

// How long the site's terminators keep the radio on a group's channel after voice. 0: they don't (a unit call, or every
// group followed without a hold: others may be talking), except a simple one, for P25_FOLLOW_REPLY_HANG_MS (W2WFP)
static uint32_t hang_ms(const p25_follow_t *f)
{
	uint32_t hold = f->cfg->hold_ms;

	if (f->view.unit_call)
		return 0;
	return hold > reply_ms(f) || (f->cfg->flags & P25_FOLLOW_ALL_GROUPS) ? hold : reply_ms(f);
}

// The voice channel followed says nobody talks: an over's end, not the call's. plain: a simple terminator; released: the
// channel's own word that it is over; own: it names the call granted
static void over_end(p25_follow_t *f, bool plain, bool released, bool own, uint32_t now)
{
	uint32_t hang = hang_ms(f);

	if (f->probe) {
		leave_as(f, LEAVE_PROBE, !released, now);	// the look found it held for nobody still
		return;
	}
	// sm00Z (XE1POC 0e9d40d, a28024e): a reused voice channel can still carry the previous call's terminator when we first
	// tune to it: before any voice only one naming the call granted counts. A site can send them ahead of the call's
	// first voice too: as long as they come, that voice has the hang time to begin
	if (!f->voice_heard && !f->tdu_wait && !own) {
		// (the first voice waited for, not a reply: whatever the wait for one is, and on every kind of channel)
		if (!f->view.unit_call && !elapsed(now, f->t_call, P25_FOLLOW_HANG_MS))
			f->t_good = now;
		return;
	}
	bool never = !hang && !reply_ms(f);
	if (released || f->view.unit_call || (!hang && !plain) || never) {
		// (without a wait the site still holds the channel: one look at it now and then for a late reply)
		leave_as(f, LEAVE_TERM, never && !released && !f->view.unit_call, now);
		return;
	}
	if (!f->tdu_wait) {
		f->tdu_wait = true;
		f->t_left = now;	// (not left yet: the wait's start)
		f->new_src = true;	// who answers is another talker
		f->view.clear = false;
	}
	f->tdu_plain = plain;
	f->t_good = f->t_call = now;	// (the longest call counts from the reply)
}

// The wait for a reply, every tick: over when the site stops holding the channel, or holds it for nobody too long
static void wait_tick(p25_follow_t *f, uint32_t now)
{
	uint32_t most = hang_ms(f), quiet = reply_ms(f);

	if (quiet > P25_FOLLOW_REPLY_HANG_MS)
		quiet = P25_FOLLOW_REPLY_HANG_MS;
	if (f->tdu_plain && most < quiet)
		most = quiet;
	bool gone = elapsed(now, f->t_good, P25_FOLLOW_HANG_LOST_MS);
	if (elapsed(now, f->t_left, most) || !(listed(f, f->view.tg) || patch_of(f, f->view.tg)) ||
	    (gone && (!f->tdu_plain || elapsed(now, f->t_left, quiet))))
		leave_as(f, LEAVE_TERM, !gone, now);
}

// Whether it is time to look back at the control channel for a call of a higher level
static bool plook_due(const p25_follow_t *f, uint32_t now)
{
	const p25_follow_cfg_t *c = f->cfg;
	uint32_t ms = c->prio_check_ms ? c->prio_check_ms : P25_FOLLOW_PRIO_CHECK_MS;

	if (!c->nprio || f->view.unit_call || f->cur_lv >= c->prio_max || c->prio_check_ms == P25_FOLLOW_PRIO_NEVER ||
	    f->good >= cc_count(f))
		return false;
	// Between overs nothing is lost by a look but the first moment of a reply: sooner, so a higher call waits no longer
	// than it would without the wait. Not once the site is silent, nor with every group followed: those waits end first
	if (f->tdu_wait) {
		if (!hang_ms(f) || !elapsed(now, f->t_left, P25_FOLLOW_PRIO_REPLY_MS) || elapsed(now, f->t_good, P25_FOLLOW_HANG_LOST_MS))
			return false;
		ms = P25_FOLLOW_PRIO_REPLY_MS;
	}
	return elapsed(now, f->t_plook, ms) && cc_hz(f, f->good);
}

// ── The transmit side: registration, affiliation, voice requests (docs/spec/p25-trunking.md 5) ──
static bool tx_on(const p25_follow_t *f)
{
	return (f->cfg->flags & P25_FOLLOW_TX) && f->cfg->unit_id;
}

static uint32_t acc_rand(p25_follow_t *f, uint32_t span)
{
	uint32_t r = f->acc.rng;

	r ^= r << 13;
	r ^= r >> 17;
	r ^= r << 5;
	f->acc.rng = r;
	return span ? r % span : 0;
}

static void acc_queue(p25_follow_t *f, uint8_t op, uint32_t now, uint32_t wait)
{
	f->acc.pend = op;
	f->acc.tries = 0;
	f->acc.sent = false;
	f->acc.t_next = now + wait;
}

static void acc_drop(p25_follow_t *f)
{
	f->acc.pend = NO_OP;
	f->acc.sent = false;
}

static void denied(p25_follow_t *f, uint8_t svc, uint8_t reason)
{
	f->view.deny_svc = svc;
	f->view.deny_reason = reason;
	count8(&f->view.denials);
}

static void reg_start(p25_follow_t *f, uint32_t now)
{
	p25_follow_acc_t *a = &f->acc;

	if (f->view.req == P25_REQ_WAIT || f->view.req == P25_REQ_QUEUED)
		f->view.req = P25_REQ_TIMEOUT;	// (registration takes the inbound side: a request in hand is dropped)
	f->view.reg = P25_REG_WAIT;
	f->view.aff_tg = 0;
	a->reg_sysid = f->view.sysid;
	a->reg_rfss = f->view.rfss;
	a->reg_site = f->view.site;
	acc_queue(f, P25_ISP_U_REG_REQ, now, acc_rand(f, 2 * P25_ACC_GAP_MS));
}

static void aff_start(p25_follow_t *f, uint32_t now)
{
	if (!f->cfg->talk_group) {
		f->view.reg = P25_REG_READY;	// nothing to affiliate to
		acc_drop(f);
		return;
	}
	f->view.reg = P25_REG_AFF;
	acc_queue(f, P25_ISP_GRP_AFF_REQ, now, acc_rand(f, P25_ACC_GAP_MS));
}

// The control channel was lost: what waited for it ends. A registration that was accepted stands; one under way
// starts again on the next control channel
static void acc_lost(p25_follow_t *f)
{
	p25_follow_acc_t *a = &f->acc;

	a->site_heard = false;
	a->cc_chan = 0;
	f->view.rfss = f->view.site = 0xFF;
	if (f->view.req == P25_REQ_WAIT || f->view.req == P25_REQ_QUEUED)
		f->view.req = P25_REQ_TIMEOUT;
	if (f->view.reg == P25_REG_WAIT || f->view.reg == P25_REG_AFF)
		f->view.reg = P25_REG_IDLE;
	acc_drop(f);
}

// The site's identity heard: registered elsewhere, register here
static void acc_site(p25_follow_t *f)
{
	p25_follow_acc_t *a = &f->acc;
	uint8_t r = f->view.reg;

	a->site_heard = true;
	if (r == P25_REG_OFF || r == P25_REG_IDLE || r == P25_REG_NO_TX)
		return;
	if (a->reg_site == 0xFF) {
		// Registration began before the site was heard: it is this one
		a->reg_sysid = f->view.sysid;
		a->reg_rfss = f->view.rfss;
		a->reg_site = f->view.site;
		return;
	}
	if (a->reg_sysid != f->view.sysid || a->reg_rfss != f->view.rfss || a->reg_site != f->view.site) {
		f->view.reg = P25_REG_IDLE;
		acc_drop(f);
	}
}

// The block in hand goes now: on the control channel's inbound frequency, through the caller
static void acc_send(p25_follow_t *f, uint32_t now)
{
	const p25_follow_cfg_t *c = f->cfg;
	p25_follow_acc_t *a = &f->acc;
	uint32_t hz = cc_tx_hz(f, f->view.cc);
	uint8_t blk[P25_TSBK_BYTES];
	p25_isp_t m;

	if (!hz) {
		if (a->pend == P25_ISP_GRP_V_REQ)
			f->view.req = P25_REQ_NO_CHAN;
		f->view.reg = P25_REG_NO_TX;
		acc_drop(f);
		return;
	}
	memset(&m, 0, sizeof m);
	m.opcode = a->pend;
	m.src = c->unit_id;
	m.tg = c->talk_group;
	m.wacn = f->view.wacn <= 0xFFFFFu ? f->view.wacn : any_wacn(c) ? 0 : c->wacn;
	m.sysid = f->view.sysid <= 0xFFFu ? f->view.sysid : any_sysid(c) ? 0 : c->sysid;
	p25_isp_make(&m, blk);
	if (!f->hooks->send || !f->hooks->send(hz, blk, f->ctx))
		count8(&f->view.send_fail);	// (as a block without an answer: sent again)
	else if (a->pend == P25_ISP_U_REG_REQ)
		count8(&f->view.reg_tx);
	else if (a->pend == P25_ISP_GRP_AFF_REQ)
		count8(&f->view.aff_tx);
	else
		count8(&f->view.req_tx);
	a->sent = true;
	a->t_sent = now;
}

// The block in hand got no answer after its last send
static void acc_no_answer(p25_follow_t *f, uint32_t now)
{
	uint8_t op = f->acc.pend;

	acc_drop(f);
	count8(&f->view.timeouts);
	if (op == P25_ISP_GRP_V_REQ) {
		f->view.req = P25_REQ_TIMEOUT;
	} else {
		f->view.reg = P25_REG_RETRY;
		f->acc.t_sent = now;
	}
}

// On the control channel held, every tick: registration when due, the block in hand sent, resent or given up
static void acc_tick(p25_follow_t *f, uint32_t now)
{
	p25_follow_acc_t *a = &f->acc;

	if (!tx_on(f))
		return;
	if (!(f->cfg->flags & P25_FOLLOW_NO_REG)) {
		if (f->view.reg == P25_REG_IDLE && (a->site_heard || elapsed(now, a->t_cc, P25_ACC_SITE_MS))) {
			reg_start(f, now);
		} else if (f->view.reg == P25_REG_RETRY && elapsed(now, a->t_sent, a->backoff)) {
			a->backoff = a->backoff * 2 > P25_ACC_RETRY_MAX ? P25_ACC_RETRY_MAX : a->backoff * 2;
			reg_start(f, now);
		}
	}
	if (a->pend == NO_OP)
		return;
	if (a->sent) {
		bool queued = f->view.req == P25_REQ_QUEUED;

		if (!elapsed(now, a->t_sent, queued ? P25_ACC_QUEUE_MS : P25_ACC_ANSWER_MS))
			return;
		if (queued || ++a->tries >= P25_ACC_TRIES) {
			acc_no_answer(f, now);
			return;
		}
		a->sent = false;
		a->t_next = now + P25_ACC_GAP_MS + acc_rand(f, 3 * P25_ACC_GAP_MS);
		return;
	}
	// Sent only after a block of this channel was heard since the tune, so its status symbols are known
	if ((int32_t)(now - a->t_next) < 0 || !a->heard)
		return;
	if (a->busy) {
		count8(&f->view.inb_busy);
		a->t_next = now + P25_ACC_BUSY_MS + acc_rand(f, 3 * P25_ACC_BUSY_MS);
		return;
	}
	acc_send(f, now);
}

// The request in hand is this one and went out at least once. An answer heard before that is not ours: a site that
// repeats its answers to a unit, or to one with our identity, must not register us without a word on the air
static bool acc_asked(const p25_follow_t *f, uint8_t op)
{
	return f->acc.pend == op && (f->acc.sent || f->acc.tries != 0);
}

// Answers addressed to us
static void acc_block(p25_follow_t *f, const p25_tsbk_t *m, uint32_t now)
{
	const p25_follow_cfg_t *c = f->cfg;
	p25_follow_acc_t *a = &f->acc;

	switch (m->kind) {
	case P25_TSBK_REG_RSP:
		if (m->u.reg.id != c->unit_id || f->view.reg != P25_REG_WAIT || !acc_asked(f, P25_ISP_U_REG_REQ))
			return;
		if (m->u.reg.rv == P25_RV_ACCEPT) {
			count8(&f->view.reg_ok);
			a->backoff = P25_ACC_RETRY_MS;
			aff_start(f, now);
		} else if (m->u.reg.rv == P25_RV_FAIL) {
			acc_drop(f);
			f->view.reg = P25_REG_RETRY;
			a->t_sent = now;
		} else {
			acc_drop(f);
			f->view.reg = P25_REG_DENIED;
			denied(f, P25_ISP_U_REG_REQ, m->u.reg.rv);
		}
		break;
	case P25_TSBK_AFF_RSP:
		if (m->u.aff.dst != c->unit_id || f->view.reg != P25_REG_AFF || m->u.aff.tg != c->talk_group ||
		    !acc_asked(f, P25_ISP_GRP_AFF_REQ))
			return;
		acc_drop(f);
		if (m->u.aff.gav == P25_RV_ACCEPT) {
			count8(&f->view.aff_ok);
			f->view.reg = P25_REG_READY;
			f->view.aff_tg = m->u.aff.tg;
		} else if (m->u.aff.gav == P25_RV_FAIL) {
			f->view.reg = P25_REG_RETRY;
			a->t_sent = now;
		} else {
			f->view.reg = P25_REG_DENIED;
			denied(f, P25_ISP_GRP_AFF_REQ, m->u.aff.gav);
		}
		break;
	case P25_TSBK_DENY:
	case P25_TSBK_QUEUED:
		// The answer names the request by its opcode
		if (m->u.rsp.dst != c->unit_id || a->pend == NO_OP || !acc_asked(f, m->u.rsp.svc))
			return;
		if (m->kind == P25_TSBK_QUEUED) {
			if (a->pend == P25_ISP_GRP_V_REQ) {
				count8(&f->view.queued);
				f->view.req = P25_REQ_QUEUED;
				a->sent = true;
				a->t_sent = now;
			}
			return;
		}
		denied(f, m->u.rsp.svc, m->u.rsp.reason);
		if (a->pend == P25_ISP_GRP_V_REQ)
			f->view.req = P25_REQ_DENIED;
		else
			f->view.reg = P25_REG_DENIED;
		acc_drop(f);
		break;
	default:
		break;
	}
}

// A grant: true when it is ours (the answer to our voice request), which tunes our voice channel
static bool acc_grant(p25_follow_t *f, uint8_t op, const p25_grant_t *g, uint32_t now)
{
	const p25_follow_cfg_t *c = f->cfg;
	uint32_t rx, tx;

	if ((f->view.req != P25_REQ_WAIT && f->view.req != P25_REQ_QUEUED) || op != P25_OP_GRP_V_GRANT ||
	    g->src != c->unit_id || g->tg != c->talk_group || !acc_asked(f, P25_ISP_GRP_V_REQ))
		return false;
	acc_drop(f);
	count8(&f->view.req_grant);
	rx = chan_hz(f, g->ch);
	tx = chan_tx_hz(f, g->ch, rx);
	if (!rx || !tx || (f->iden[g->ch >> 12].flags & IDEN_TDMA)) {
		f->view.req = P25_REQ_NO_CHAN;
		return true;
	}
	f->view.req = P25_REQ_TALK;
	f->view.state = P25_FOLLOW_VOICE;
	f->view.voice_hz = rx;
	f->view.talk_hz = tx;
	f->view.unit_call = false;
	f->view.enc = false;
	f->view.tg = g->tg;
	f->view.src = c->unit_id;
	f->view.dst = 0;
	f->left_ch = f->acc.talk_ch = g->ch;
	f->t_call = f->t_good = now;
	tune(f, rx, P25_FOLLOW_TUNE_TALK, g->tg);
	return true;
}

// ── sm00Z (RadioFoundry d290b8a5): the regroup blocks (TIA-102.AABH sections 2-5), receive only ──
static uint16_t group_word(const uint8_t *p)
{
	return (uint16_t)(p[0] << 8 | p[1]);
}

// A manufacturer's block of this control channel (CRC held): MFID A4 patch/simulselect, MFID 90 supergroup add,
// delete, and its grants. Only patches with a Priority 1 member are kept
static void regroup(p25_follow_t *f, const uint8_t b[P25_TSBK_BYTES], uint32_t now)
{
	uint8_t op = b[0] & 0x3F, mfid = b[1];
	p25_follow_patch_t *have = NULL;

	if (b[0] & P25_TSBK_P)
		return;	// protected: its arguments are encrypted
	if (mfid == 0xA4 && op == 0x30) {
		uint8_t opts = b[2];
		uint16_t sg = group_word(b + 3), wg = group_word(b + 8);
		if (!sg || !(opts & 31))
			return;
		for (uint8_t i = 0; i < P25_FOLLOW_PATCHES; i++)
			if (f->patch[i].sg == sg && f->patch[i].opts)
				have = &f->patch[i];
		bool seq = have && (opts & 31) == (have->opts & 31);
		if (!(opts & 0x20)) {
			// Removed: the patch as announced (this sequence; a group named must be its member)
			if (have && seq && (!(opts & 0x40) || wg == have->member))
				patch_drop(f, have);
			return;
		}
		if (have && !seq)
			patch_drop(f, have);	// a new sequence: the old membership ends
		// Another member's announcement doesn't renew ours (ours may have been removed)
		if ((opts & 0x40) && patch_member_ok(f, wg))
			patch_set(f, sg, wg, opts, now);
		return;
	}
	if (mfid != 0x90)
		return;
	uint16_t sg = group_word(b + 2);
	if (op <= 1) {
		if (!sg)
			return;
		for (uint8_t i = 0; i < P25_FOLLOW_PATCHES; i++)
			if (f->patch[i].sg == sg && !f->patch[i].opts)
				have = &f->patch[i];
		uint16_t m = 0;
		for (uint8_t i = 4; i <= 8; i += 2) {
			uint16_t id = group_word(b + i);
			if (op == 1 && have && (id == have->member || id == sg)) {
				patch_drop(f, have);
				return;
			}
			if (op == 0 && !m && patch_member_ok(f, id))
				m = id;
		}
		if (m)
			patch_set(f, sg, m, 0, now);
		return;
	}
	if (op != 2 && op != 3)
		return;
	// The supergroup's grant and update: the standard group grant's and update's layouts
	uint8_t g[P25_TSBK_BYTES] = { 0 };
	p25_tsbk_t m;

	g[0] = op == 2 ? P25_OP_GRP_V_GRANT : P25_OP_GRP_V_UPDT;
	memcpy(g + 2, b + 2, 8);
	if (!p25_tsbk_parse(g, &m))
		return;
	const p25_grant_t *gr = &m.u.grant;
	count(&f->view.grants);
	if (f->view.req == P25_REQ_WAIT || f->view.req == P25_REQ_QUEUED)
		return;
	const p25_follow_patch_t *p = patch_of(f, gr->tg);
	if (p && !p->opts)
		consider(f, m.opcode, false, gr->ch, gr->tg, 0, gr->src, gr->has_svc, gr->svc, now);
	else if (gr->ch2 && (p = patch_of(f, gr->tg2)) != NULL && !p->opts)
		consider(f, m.opcode, false, gr->ch2, gr->tg2, 0, 0, false, 0, now);
}

static void patch_expire(p25_follow_t *f, uint32_t now)
{
	for (uint8_t i = 0; i < P25_FOLLOW_PATCHES; i++)
		if (f->patch[i].sg && elapsed(now, f->patch[i].t, P25_FOLLOW_REGROUP_MS))
			patch_drop(f, &f->patch[i]);
}

// ── Blocks ──
// A message of the control channel, from a one-block TSBK or (scanner fork) an alternate-format trunking packet
static void on_msg(p25_follow_t *f, const p25_tsbk_t *mp, bool known, uint16_t nac, uint32_t now)
{
	const p25_follow_cfg_t *c = f->cfg;
	uint8_t st = f->view.state;
	p25_tsbk_t m = *mp;

	if (st != P25_FOLLOW_HUNT && st != P25_FOLLOW_CONTROL)
		return;
	if (c->nac != P25_NAC_ANY && nac != c->nac) {
		// Another system on the frequency
		count(&f->view.wrong_sys);
		if (st == P25_FOLLOW_HUNT && f->phase != PH_BACKOFF)
			hunt_next(f, now);
		return;
	}
	if (m.kind == P25_TSBK_MFR) {
		count(&f->view.mfr);
	} else if (f->view.op[m.opcode] != UINT8_MAX) {
		f->view.op[m.opcode]++;
	}
	if (st == P25_FOLLOW_HUNT) {
		bool need = !any_wacn(c) || !any_sysid(c);

		// A system identity: it decides the candidate
		// Scanner (P25_FOLLOW_ID_LENIENT, never with TX): RFSS status settles it on the system ID alone too; the WACN
		// is checked when a network status comes (CONTROL below)
		bool lenient = (c->flags & P25_FOLLOW_ID_LENIENT) && !(c->flags & P25_FOLLOW_TX);

		if (known && (m.kind == P25_TSBK_NET || (m.kind == P25_TSBK_RFSS && (any_wacn(c) || lenient)))) {
			uint16_t sysid = m.kind == P25_TSBK_NET ? m.u.net.sysid : m.u.site.sysid;
			bool ok = (any_sysid(c) || sysid == c->sysid) && (m.kind != P25_TSBK_NET || any_wacn(c) || m.u.net.wacn == c->wacn);

			if (!ok) {
				count(&f->view.wrong_sys);
				if (f->phase != PH_BACKOFF)
					hunt_next(f, now);
				return;
			}
			f->have_id = true;
		}
		// sm00Z: its own sites alone: the site it names decides
		if (own_only(f)) {
			f->have_id = known && m.kind == P25_TSBK_RFSS && own_site(f, m.u.site.rfss, m.u.site.site);
			if (!f->have_id && known && m.kind == P25_TSBK_RFSS) {
				f->roam_gap = P25_FOLLOW_ROAM_GAP_MAX;	// (a survey that chose it isn't made again soon)
				if (f->phase != PH_BACKOFF)
					hunt_next(f, now);
				return;
			}
			need = true;
			lenient = false;
		}
		// Scanner (lenient): any block of the right NAC holds it, as with an identity of any; an identity heard
		// that differs is refused (above), or sends it hunting later (CONTROL below)
		if (need && !f->have_id && !lenient) {
			if (f->phase == PH_DWELL) {
				f->phase = PH_IDENT;
				f->t_state = now;
			}
			return;
		}
		accept(f, nac, now);
	}
	f->t_good = now;
	f->acc.heard = true;
	patch_expire(f, now);	// sm00Z
	if (!known)
		return;
	switch (m.kind) {
	case P25_TSBK_IDEN:
		iden_learn(f, &m.u.iden);
		break;
	case P25_TSBK_NET:
		if ((!any_wacn(c) && m.u.net.wacn != c->wacn) || (!any_sysid(c) && m.u.net.sysid != c->sysid)) {
			// The channel held now speaks for another system
			count(&f->view.wrong_sys);
			f->good = cc_after(f, now);
			hunt_start(f, now);
			return;
		}
		if (f->view.sysid != m.u.net.sysid || f->view.wacn != m.u.net.wacn)
			patch_clear(f);	// sm00Z: another system's patches
		f->ret = P25_FOLLOW_CC_NONE;	// sm00Z: the move was right
		f->view.wacn = m.u.net.wacn;
		f->view.sysid = m.u.net.sysid;
		f->acc.cc_chan = m.u.net.ch;
		break;
	case P25_TSBK_RFSS:
		if ((c->flags & P25_FOLLOW_ID_LENIENT) && !any_sysid(c) && m.u.site.sysid != c->sysid) {
			// Scanner: held before its identity was heard, and it names another system
			count(&f->view.wrong_sys);
			f->good = cc_after(f, now);
			hunt_start(f, now);
			return;
		}
		if (own_only(f) && !own_site(f, m.u.site.rfss, m.u.site.site)) {
			// sm00Z: another area's site on the same frequency
			f->good = cc_after(f, now);
			hunt_start(f, now);
			return;
		}
		f->ret = P25_FOLLOW_CC_NONE;	// sm00Z: the move was right
		// Scanner fork: another site than the one whose neighbors were learned: learn this one's
		if (f->site_known && (m.u.site.rfss != f->at_rfss || m.u.site.site != f->at_site))
			learn_reset(f);
		f->site_known = true;
		f->at_rfss = m.u.site.rfss;
		f->at_site = m.u.site.site;
		if (f->view.sysid != m.u.site.sysid)
			patch_clear(f);	// sm00Z
		f->view.sysid = m.u.site.sysid;
		f->view.rfss = m.u.site.rfss;
		f->view.site = m.u.site.site;
		f->acc.cc_chan = m.u.site.ch;
		site_note(f, m.u.site.rfss, m.u.site.site, f->view.cc_hz, true);	// sm00Z
		acc_site(f);
		break;
	case P25_TSBK_ADJ:
		if (any_sysid(c) || m.u.site.sysid == c->sysid) {
			cc_learn(f, m.u.site.ch);
			near_add(f, m.u.site.ch);	// sm00Z
			if (m.u.site.sysid == f->view.sysid)	// sm00Z
				site_note(f, m.u.site.rfss, m.u.site.site, chan_hz(f, m.u.site.ch), false);
		}
		break;
	case P25_TSBK_SCCB:
		cc_learn(f, m.u.sccb.ch[0]);
		cc_learn(f, m.u.sccb.ch[1]);
		for (uint8_t i = 0; i < 2; i++)	// sm00Z
			if (m.u.sccb.ch[i])
				site_note(f, m.u.sccb.rfss, m.u.sccb.site, chan_hz(f, m.u.sccb.ch[i]), false);
		break;
	case P25_TSBK_GRANT: {
		const p25_grant_t *g = &m.u.grant;

		count(&f->view.grants);
		// sm00Z (RadioFoundry d290b8a5): a member's own grant ends a patch, not a simulselect
		for (uint8_t i = 0; i < P25_FOLLOW_PATCHES && !g->unit; i++) {
			p25_follow_patch_t *p = &f->patch[i];
			if (p->sg && !(p->opts & 0x80) && (g->tg == p->member || (g->ch2 && g->tg2 == p->member)))
				patch_drop(f, p);
		}
		// While we ask for a channel, nothing else is followed
		if (acc_grant(f, m.opcode, g, now) || f->view.req == P25_REQ_WAIT || f->view.req == P25_REQ_QUEUED)
			break;
		if (!consider(f, m.opcode, g->unit, g->ch, g->tg, g->dst, g->src, g->has_svc, g->svc, now) && g->ch2 &&
		    m.opcode == P25_OP_GRP_V_UPDT)
			consider(f, m.opcode, false, g->ch2, g->tg2, 0, 0, false, 0, now);
		break;
	}
	case P25_TSBK_REG_RSP:
	case P25_TSBK_AFF_RSP:
	case P25_TSBK_DENY:
	case P25_TSBK_QUEUED:
		if (tx_on(f))
			acc_block(f, &m, now);
		break;
	default:
		break;
	}
}

static void on_block(p25_follow_t *f, const uint8_t blk[P25_TSBK_BYTES], uint16_t nac, uint32_t now)
{
	p25_tsbk_t m;
	bool known = p25_tsbk_parse(blk, &m);

	on_msg(f, &m, known, nac, now);
	// sm00Z: the regroup blocks, from the control channel held
	if (m.kind == P25_TSBK_MFR && f->view.state == P25_FOLLOW_CONTROL && (f->cfg->nac == P25_NAC_ANY || nac == f->cfg->nac))
		regroup(f, blk, now);
}

// ── Entry points ──
static void view_begin(p25_follow_t *f) { f->seq++; }
static void view_end(p25_follow_t *f) { f->seq++; }

void p25_follow_begin(p25_follow_t *f, const p25_follow_cfg_t *cfg, const p25_follow_hooks_t *hooks, void *ctx,
		      uint32_t now)
{
	memset(f, 0, sizeof *f);
	f->cfg = cfg;
	f->hooks = hooks;
	f->ctx = ctx;
	f->good = P25_FOLLOW_CC_NONE;
	f->again = f->ret = P25_FOLLOW_CC_NONE;	// sm00Z
	f->view.wacn = UINT32_MAX;
	f->view.sysid = UINT16_MAX;
	f->view.rfss = f->view.site = f->view.slot = 0xFF;
	for (uint8_t n = 0; cfg->iden && n < P25_FOLLOW_IDENS; n++) {
		const p25_follow_iden_t *p = &cfg->iden[n];
		p25_follow_iden_e *i = &f->iden[n];

		if (!(cfg->iden_set & (1u << n)) || !p->base_hz || p->spacing_hz % 5 || !p->spacing_hz ||
		    p->spacing_hz / 5 > UINT16_MAX)
			continue;
		i->base_hz = p->base_hz;
		i->spacing5 = (uint16_t)(p->spacing_hz / 5);
		i->slots = p->slots > 1 ? p->slots : 1;
		i->flags = (uint8_t)(IDEN_VALID | IDEN_PROG | (p->tdma ? IDEN_TDMA : 0));
		// The transmit offset in 250 kHz units where it is a multiple of them, else in spacings; 0 is not known
		if (p->tx_off_hz && p->tx_off_hz % 250000 == 0 && p->tx_off_hz / 250000 <= INT16_MAX &&
		    p->tx_off_hz / 250000 >= -INT16_MAX) {
			i->tx_off = (int16_t)(p->tx_off_hz / 250000);
			i->flags |= IDEN_OFF;
		} else if (p->tx_off_hz && p->tx_off_hz % (int32_t)p->spacing_hz == 0 &&
			   p->tx_off_hz / (int32_t)p->spacing_hz <= INT16_MAX && p->tx_off_hz / (int32_t)p->spacing_hz >= -INT16_MAX) {
			i->tx_off = (int16_t)(p->tx_off_hz / (int32_t)p->spacing_hz);
			i->flags |= IDEN_OFF | IDEN_OFF_STEP;
		}
		f->view.idens |= (uint16_t)(1u << n);
	}
	f->acc.pend = NO_OP;
	f->acc.backoff = P25_ACC_RETRY_MS;
	f->acc.rng = (cfg->unit_id * 2654435761u) ^ now ^ 0x5A5A5A5Au;
	if (!f->acc.rng)
		f->acc.rng = 1;
	f->view.reg = !tx_on(f) || (cfg->flags & P25_FOLLOW_NO_REG) ? P25_REG_OFF : P25_REG_IDLE;
	f->view.deny_svc = 0xFF;
	f->seq = 1;
	f->first = true;
	hunt_start(f, now);
	f->seq = 2;
}

void p25_follow_end(p25_follow_t *f)
{
	view_begin(f);
	f->view.state = P25_FOLLOW_OFF;
	view_end(f);
}

void p25_follow_retuned(p25_follow_t *f, uint32_t now)
{
	view_begin(f);
	f->tuning = false;
	// Timers run from the moment the receiver is there
	f->t_state = now;
	if (f->view.state == P25_FOLLOW_VOICE) {
		f->t_call = f->t_good = now;
	} else if (f->view.state == P25_FOLLOW_CONTROL) {
		f->t_good = now;
		// sm00Z: time on voice channels doesn't age the patches (their announcements come on the control channel)
		for (uint8_t i = 0; i < P25_FOLLOW_PATCHES; i++)
			if (f->patch[i].sg)
				f->patch[i].t = now;
	}
	view_end(f);
}

void p25_follow_tsbk(p25_follow_t *f, const uint8_t blk[P25_TSBK_BYTES], uint16_t nac, uint32_t now)
{
	if (f->tuning || f->view.state == P25_FOLLOW_OFF || f->surveying)
		return;
	if (f->plook) {
		view_begin(f);
		plook_block(f, blk, now);	// scanner fork: priority look
		view_end(f);
		return;
	}
	view_begin(f);
	f->view.blocks++;
	on_block(f, blk, nac, now);
	view_end(f);
}

// Scanner fork: priority: a block heard on the control channel during a look back from a call: a grant (or update)
// of a wanted talk group of a higher level than the call's moves there
static void plook_block(p25_follow_t *f, const uint8_t blk[P25_TSBK_BYTES], uint32_t now)
{
	p25_tsbk_t m;

	if (!p25_tsbk_parse(blk, &m) || m.kind != P25_TSBK_GRANT || m.u.grant.unit)
		return;
	const p25_grant_t *g = &m.u.grant;
	uint16_t ch[2] = { g->ch, m.opcode == P25_OP_GRP_V_UPDT ? g->ch2 : 0 };
	uint16_t tg[2] = { g->tg, m.opcode == P25_OP_GRP_V_UPDT ? g->tg2 : 0 };
	for (int k = 0; k < 2 && f->plook; k++) {
		bool em = k == 0 && g->has_svc && (g->svc & P25_SVC_EMERGENCY);
		if (!ch[k] || !tg[k] || tg[k] == f->view.tg || !group_wanted(f, tg[k], now) ||
		    (!em && prio_of(f, tg[k]) <= f->cur_lv) || (em && f->cur_lv == 0xFF))
			continue;
		uint16_t was = f->view.tg;
		f->prio_go = true;
		bool moved = consider(f, m.opcode, false, ch[k], tg[k], 0, k ? 0 : g->src, k ? false : g->has_svc,
				      k ? 0 : g->svc, now);
		f->prio_go = false;
		if (moved && f->view.tg != was)
			count(&f->view.prio_jumps);
	}
}

// sm00Z (XE1POC a28024e): a TDULC whose link control is the granted group call's: its group and its talker. A tail
// left by the previous call on the channel has another talker (a plain TDU carries no link control: it can't tell)
static bool term_names_grant(const p25_follow_t *f, const uint8_t raw[P25_LC_BYTES])
{
	p25_lc_t lc;

	if (f->view.unit_call || !f->view.src || !p25_lc_parse(raw, &lc))
		return false;
	return lc.lcf == P25_LCF_GROUP && lc.tgid == f->view.tg && lc.src == f->view.src;
}

void p25_follow_unit(p25_follow_t *f, const p25_rx_unit_t *u, uint32_t now)
{
	uint8_t blk[P25_TSBK_BYTES];

	if (f->tuning || f->view.state == P25_FOLLOW_OFF || f->surveying)	// scanner fork: a survey only measures
		return;
#if CONFIG_TRACE_LOG
	trace_now = now;
	if (f->view.state == P25_FOLLOW_VOICE && !f->plook)
		trace_voice(f, u->duid, u->nac);
#endif
	if (f->plook) {
		// Scanner fork: priority: on the control channel for a look: its grants only
		if (u->duid == P25_DUID_TSDU) {
			view_begin(f);
			uint8_t n = u->nsyms <= p25_blocks_syms(1) ? 1 : u->nsyms <= p25_blocks_syms(2) ? 2 : 3;
			for (uint8_t k = 0; k < n && f->plook && !f->tuning; k++)
				if (p25_block_get(u->air, k, blk) >= 0) {
#if CONFIG_TRACE_LOG
					trace_message(f, u, blk, NULL);
#endif
					plook_block(f, blk, now);
				}
			view_end(f);
		}
		return;
	}
	view_begin(f);
	switch (u->duid) {
	case P25_DUID_TSDU: {
		uint8_t n = u->nsyms <= p25_blocks_syms(1) ? 1 : u->nsyms <= p25_blocks_syms(2) ? 2 : 3;
		uint16_t nss = (uint16_t)(u->nsyms / 36);

		// The site's status symbols say whether its inbound channel is busy: the last one of the unit counts
		if (nss)
			f->acc.busy = p25_status_get(u->air, (uint16_t)(nss - 1)) == P25_SS_BUSY;

		f->in_unit = true;
		f->old_kept = false;
		for (uint8_t k = 0; k < n && !f->tuning; k++) {
			if (p25_block_get(u->air, k, blk) < 0) {
				f->view.crc_fail++;
				continue;
			}
			f->view.blocks++;
#if CONFIG_TRACE_LOG
			trace_message(f, u, blk, NULL);
#endif
			on_block(f, blk, u->nac, now);
		}
		f->in_unit = false;
		if (f->old_kept && !f->tuning && f->view.state == P25_FOLLOW_CONTROL) {
			f->old_go = true;
			consider(f, f->old.op, false, f->old.ch, f->old.tg, 0, f->old.src, f->old.has_svc, f->old.svc, now);
			f->old_go = false;
		}
		break;
	}
	case P25_DUID_PDU: {
		p25_mbt_t h;

		if (f->view.state == P25_FOLLOW_VOICE)
			break;
		if (p25_block_get(u->air, 0, blk) < 0) {
			f->view.crc_fail++;
		} else if (p25_mbt_parse(blk, &h)) {
			count(&f->view.mbt);
			f->view.mbt_op = h.opcode;
			// Scanner fork: the network, RFSS and adjacent site status as packets (sites that send them only so)
			// are read as their one-block forms. One data block, its packet CRC checked
			uint8_t d[P25_TSBK_BYTES];
			p25_tsbk_t m;
#if CONFIG_TRACE_LOG
			if (h.blocks == 1 && u->nsyms >= p25_blocks_syms(2) && p25_block_raw(u->air, 1, d) >= 0 && p25_packet_crc_ok(d, 8))
				trace_message(f, u, blk, d);
#endif
			if (h.format == P25_PDU_FMT_AMBTC && h.mfid == 0 && h.blocks == 1 &&
			    (h.opcode == P25_OP_NET_STS_BCST || h.opcode == P25_OP_RFSS_STS_BCST ||
			     h.opcode == P25_OP_ADJ_STS_BCST) && u->nsyms >= p25_blocks_syms(2)) {
				if (p25_block_raw(u->air, 1, d) >= 0 && p25_packet_crc_ok(d, 8) && p25_mbt_status(&h, blk, d, &m)) {
					f->view.blocks++;
					on_msg(f, &m, true, u->nac, now);
				} else {
					f->view.crc_fail++;
				}
			} else if (h.format == P25_PDU_FMT_AMBTC && h.mfid == 0 && h.opcode == P25_OP_GRP_V_GRANT && h.blocks == 1 &&
				   u->nsyms >= p25_blocks_syms(2)) {
				// sm00Z: a group's grant with both channels, as its one-block form. Its data block starts with two reserved
				// octets, unlike the supergroup's below: the channel (T) is at 2, the channel (R) at 4, the group at 6
				if (p25_block_raw(u->air, 1, d) >= 0 && p25_packet_crc_ok(d, 8)) {
					uint8_t g[P25_TSBK_BYTES] = { P25_TSBK_LB | P25_OP_GRP_V_GRANT, 0, blk[8], d[2], d[3], d[6],
								      d[7], blk[3], blk[4], blk[5] };
					f->view.blocks++;
					on_block(f, g, u->nac, now);
				} else {
					f->view.crc_fail++;
				}
			} else if (h.format == P25_PDU_FMT_AMBTC && h.mfid == 0x90 && h.opcode == 2 && h.sap == 61 &&
				   h.blocks == 1 && u->nsyms >= p25_blocks_syms(2) && f->view.state == P25_FOLLOW_CONTROL &&
				   (f->cfg->nac == P25_NAC_ANY || u->nac == f->cfg->nac)) {
				// sm00Z (RadioFoundry d290b8a5): MFID 90's explicit supergroup grant (AABH 4.4.3.1), as its one-block
				// form: the outbound channel (all a receiver needs), the supergroup, the source
				if (p25_block_raw(u->air, 1, d) >= 0 && p25_packet_crc_ok(d, 8)) {
					uint8_t g[P25_TSBK_BYTES] = { P25_TSBK_LB | 2, 0x90, blk[8], d[0], d[1], d[4], d[5],
								      blk[3], blk[4], blk[5] };
					f->view.blocks++;
					f->t_good = now;
					regroup(f, g, now);
				} else {
					f->view.crc_fail++;
				}
			}
		} else {
			count(&f->view.pdu_other);
		}
		break;
	}
	case P25_DUID_HDU:
	case P25_DUID_LDU1:
	case P25_DUID_LDU2:
		if (f->view.state == P25_FOLLOW_VOICE) {
			f->t_good = now;
			f->tdu_wait = false;	// W2WFP: the reply, on the channel we waited on
			f->probe = false;	// ... or looked at
			f->voice_heard = true;
		}
		break;
	case P25_DUID_TDU:
	case P25_DUID_TDULC: {
		// W2WFP (w2wfp.md 27): a talker let go. A site that keeps the channel for the group (message trunking, hang
		// time) answers the reply there, its grant only updated on the control channel, which the rejoin rule above
		// skips: stay for the reply until the site releases the channel or nothing comes (over_end, wait_tick)
		// (on our own voice channel the caller ends it: p25_follow_talk_end)
		bool lc = u->duid == P25_DUID_TDULC && f->view.state == P25_FOLLOW_VOICE && p25_tdulc_get(u->air, blk) >= 0;

		if (f->view.state == P25_FOLLOW_VOICE && f->view.req != P25_REQ_TALK)
			over_end(f, u->duid == P25_DUID_TDU, lc && blk[0] == P25_LCF_RELEASE, lc && term_names_grant(f, blk), now);
		break;
	}
	default:
		break;
	}
	view_end(f);
}

// The call names its talker: the grant's stands, but the reply on a channel kept is another one's
static void talker(p25_follow_t *f, uint32_t src)
{
	if (src && (!f->view.src || (f->new_src && !f->tdu_wait))) {
		f->view.src = src;
		f->new_src = false;
	}
}

void p25_follow_call(p25_follow_t *f, const p25_call_t *c, uint32_t now)
{
	if (f->tuning || f->view.state != P25_FOLLOW_VOICE || f->view.req == P25_REQ_TALK || f->plook)
		return;
	view_begin(f);
	// Scanner fork: the call's own link control says emergency (a site that leaves it out of the grant)
	if (c->have_lc && c->lc.lcf == P25_LCF_GROUP && c->lc.emergency && c->lc.tgid == f->view.tg && f->cur_lv != 0xFF) {
		f->cur_lv = 0xFF;
		emerg_note(f, f->view.tg, c->lc.src);
	}
	// sm00Z: an emergency joined from a grant update, which names no caller: the call itself does, a moment later
	if (c->have_lc && c->lc.lcf == P25_LCF_GROUP && f->cur_lv == 0xFF && !f->view.unit_call && c->lc.tgid == f->view.tg &&
	    f->view.emerg_tg == f->view.tg && !f->view.emerg_src)
		f->view.emerg_src = c->lc.src;
	if (c->have_lc && c->lc.lcf == P25_LCF_GROUP && !f->view.unit_call && c->lc.tgid != f->view.tg &&
	    (!c->lc.tgid || c->lc.tgid != p25_follow_alias(f))) {
		// Not the call granted (the channel was given to another one meanwhile). sm00Z (RadioFoundry d290b8a5): its
		// grants repeated are not taken again for a moment
		count(&f->view.wrong_call);
		leave(f, f->probe ? LEAVE_PROBE : LEAVE_WRONG, now);
	} else if ((c->have_alg && c->algid != P25_ALGID_CLEAR) || (c->have_lc && c->lc.regroup_enc)) {
		f->view.enc = true;
		if (f->cfg->flags & P25_FOLLOW_SKIP_ENC) {
			count(&f->view.enc_skip);
			refuse(f, P25_REFUSE_ENC, f->view.tg);
			leave(f, LEAVE_ENC, now);
		}
	} else if (c->have_lc) {
		talker(f, c->lc.src);
	}
	view_end(f);
}

uint16_t p25_follow_alias(const p25_follow_t *f)
{
	if (f->view.unit_call || !f->view.tg)
		return 0;
	for (uint8_t i = 0; i < P25_FOLLOW_PATCHES; i++) {
		const p25_follow_patch_t *p = &f->patch[i];
		if (p->sg && (p->opts & 0x80) && p->member == f->view.tg && patch_member_ok(f, p->member))
			return p->sg;
	}
	return 0;
}

void p25_follow_own_changed(p25_follow_t *f, uint32_t now)
{
	if (f->view.state == P25_FOLLOW_OFF)
		return;
	view_begin(f);
	f->again = f->ret = P25_FOLLOW_CC_NONE;
	f->lost_hz = 0;		// (the list is another one)
	f->nnear = f->near_n = 0;
	if (f->view.state != P25_FOLLOW_HUNT && own_only(f)) {
		// On one of its own sites, by a frequency the codeplug has: it stays
		uint16_t i = 0, n = cc_count(f);
		while (i < n && cc_hz(f, i) != f->view.cc_hz)
			i++;
		if (i < n && !f->surveying && own_site(f, f->view.rfss, f->view.site)) {
			f->good = f->view.cc = i;
		} else {
			f->surveying = f->view.surveying = f->look = f->sv_first = false;
			f->good = P25_FOLLOW_CC_NONE;
			leave(f, LEAVE_OTHER, now);
			if (f->view.state != P25_FOLLOW_HUNT)
				hunt_start(f, now);
		}
	} else if (f->view.state == P25_FOLLOW_HUNT) {
		hunt_start(f, now);
	}
	view_end(f);
}

void p25_follow_lockout_changed(p25_follow_t *f, uint32_t now)
{
	const p25_follow_cfg_t *c = f->cfg;

	if (f->view.state != P25_FOLLOW_VOICE || f->view.unit_call || f->view.req == P25_REQ_TALK)
		return;
	for (uint8_t i = 0; i < c->nlockout; i++) {
		if (c->lockout[i] == f->view.tg || (f->view.patch_tg && c->lockout[i] == f->view.patch_tg)) {
			view_begin(f);
			if (f->pend && f->pend_tg == f->view.tg)
				f->pend = false;
			leave(f, LEAVE_OTHER, now);
			view_end(f);
			return;
		}
	}
}

void p25_follow_rssi(p25_follow_t *f, int16_t dbm, uint32_t now)
{
	const p25_follow_cfg_t *c = f->cfg;

	if (!f->tuning && f->view.state == P25_FOLLOW_HUNT && f->phase == PH_DWELL &&
	    elapsed(now, f->t_state, P25_FOLLOW_ROAM_SETTLE_MS) && dbm > f->sv_peak)
		f->sv_peak = dbm;	// sm00Z: for the quick pass (p25_follow_tick)
	if (f->tuning || f->view.state != P25_FOLLOW_CONTROL)
		return;
	view_begin(f);
	if (f->surveying) {
		if (elapsed(now, f->t_state, P25_FOLLOW_ROAM_SETTLE_MS) && dbm > f->sv_peak)
			f->sv_peak = dbm;
	} else if (elapsed(now, f->t_state, P25_FOLLOW_ROAM_SETTLE_MS)) {
		// The held one's level: a running average (an eighth of each reading)
		f->view.looking = false;
		if (!f->rssi_have) {
			f->rssi_avg = dbm;
			f->rssi_have = true;
		} else {
			f->rssi_avg = (int16_t)(f->rssi_avg + (dbm - f->rssi_avg) / 8);
		}
		f->view.rssi = f->rssi_avg;
		int16_t thr = c->roam_dbm ? c->roam_dbm : P25_FOLLOW_ROAM_DBM;
		// sm00Z: the first one found since begin: compared once with the others, whatever its level
		if (f->first && roam_on(c) && elapsed(now, f->acc.t_cc, P25_FOLLOW_ROAM_FIRST_MS) &&
		    elapsed(now, f->t_state, P25_FOLLOW_ROAM_FIRST_MS)) {
			f->first = false;
			if (cc_count(f) > 1 && f->rssi_avg >= thr) {
				f->sv_first = true;
				survey_start(f, now);
				view_end(f);
				return;
			}
		}
		if (roam_on(c) && cc_count(f) > 1 && f->rssi_avg < thr) {
			if (!f->t_weak)
				f->t_weak = now | 1u;
			else if (elapsed(now, f->t_weak, P25_FOLLOW_ROAM_WEAK_MS) &&
				 (!f->t_roam || elapsed(now, f->t_roam, f->roam_gap ? f->roam_gap : P25_FOLLOW_ROAM_GAP_MS)))
				survey_start(f, now);
		} else {
			f->t_weak = 0;
		}
		if (roam_on(c) && cc_count(f) > 1 && !f->first && !f->surveying)
			look_start(f, now);	// sm00Z
	}
	view_end(f);
}

#if CONFIG_P25_PHASE2
void p25_follow_slot(p25_follow_t *f, uint8_t ev, uint32_t src, uint32_t now)
{
	if (f->tuning || f->view.state != P25_FOLLOW_VOICE || f->view.slot == 0xFF)
		return;
#if CONFIG_TRACE_LOG
	trace_now = now;
	trace_voice(f, TRACE_P25_SLOT | ev, 0);
#endif
	view_begin(f);
	switch (ev) {
	case P25_FOLLOW_SLOT_VOICE:
		f->t_good = now;
		f->tdu_wait = f->probe = false;
		f->voice_heard = true;
		talker(f, src);
		break;
	case P25_FOLLOW_SLOT_END:
	case P25_FOLLOW_SLOT_FREE:
		over_end(f, false, ev == P25_FOLLOW_SLOT_FREE, false, now);
		break;
	case P25_FOLLOW_SLOT_ENC:
		f->view.enc = true;
		if (f->cfg->flags & P25_FOLLOW_SKIP_ENC) {
			count(&f->view.enc_skip);
			refuse(f, P25_REFUSE_ENC, f->view.tg);
			leave(f, LEAVE_ENC, now);
		}
		break;
	default:
		break;
	}
	view_end(f);
}
#endif

void p25_follow_tick(p25_follow_t *f, uint32_t now)
{
#if CONFIG_TRACE_LOG
	static uint32_t minute;
	trace_now = now;
	if (elapsed(now, minute, 60000)) {
		uint8_t b[8];
		minute = now;
		memcpy(b, &f->view.blocks, 4);
		memcpy(&b[4], &f->view.crc_fail, 4);
		tracelog_put(TRACE_P25_COUNT, trace_level(f), b, sizeof b, now);
	}
#endif
	const p25_follow_cfg_t *c = f->cfg;

	if (f->tuning || f->view.state == P25_FOLLOW_OFF)
		return;
	view_begin(f);
	switch (f->view.state) {
	case P25_FOLLOW_HUNT:
		if (c->fallback_ms && !f->view.fallback && elapsed(now, f->t_nocc, c->fallback_ms)) {
			f->view.fallback = true;
			if (f->hooks->fallback)
				f->hooks->fallback(f->ctx);
		}
		if (f->phase == PH_DWELL && f->quick && f->sv_peak != INT16_MIN && f->sv_peak < P25_FOLLOW_QUICK_DBM &&
		    elapsed(now, f->t_state, P25_FOLLOW_QUICK_MS)) {
			hunt_next(f, now);	// sm00Z
		} else if (f->phase == PH_DWELL && elapsed(now, f->t_state, P25_FOLLOW_DWELL_MS)) {
			hunt_next(f, now);
		} else if (f->phase == PH_IDENT && elapsed(now, f->t_state, P25_FOLLOW_ID_MS)) {
			hunt_next(f, now);
		} else if (f->phase == PH_BACKOFF && elapsed(now, f->t_state, f->backoff)) {
			f->backoff = f->backoff * 2 > P25_FOLLOW_BACKOFF_MAX ? P25_FOLLOW_BACKOFF_MAX : f->backoff * 2;
			f->tried = 0;
			hunt_try(f, now);
		}
		break;
	case P25_FOLLOW_CONTROL:
		if (f->surveying) {
			survey_tick(f, now);	// scanner fork: away measuring; the control channel's timers wait
		} else if (f->pend && elapsed(now, f->t_pend, c->prio_window_ms ? c->prio_window_ms : P25_FOLLOW_PRIO_WINDOW_MS)) {
			// Scanner fork: priority: the best call held back is followed now
			f->pend = false;
			f->prio_go = true;
			consider(f, f->pend_op, false, f->pend_ch, f->pend_tg, 0, f->pend_src, f->pend_has_svc, f->pend_svc, now);
			f->prio_go = false;
		} else if (elapsed(now, f->t_good, P25_FOLLOW_CC_LOST_MS)) {
			count(&f->view.cc_lost);
			if (f->ret != P25_FOLLOW_CC_NONE) {	// sm00Z: just moved, and it never named itself: back
				f->good = cc_after(f, now);
			} else if (!f->lost_hz || f->lost_n >= P25_FOLLOW_LOST_LOOKS) {
				f->lost_hz = f->view.cc_hz;	// sm00Z: gone back to when it is there again
				f->lost_gap = P25_FOLLOW_LOST_MS;
				f->lost_n = 0;
			}
			hunt_start(f, now);
		} else {
			acc_tick(f, now);
		}
		break;
	case P25_FOLLOW_VOICE:
		if (f->view.req == P25_REQ_TALK) {
			// We transmit there and hear nothing: only the end the caller reports, or a limit, brings us back
			if (elapsed(now, f->t_call, P25_ACC_TALK_MAX_MS)) {
				f->view.req = P25_REQ_IDLE;
				leave(f, LEAVE_OTHER, now);
			}
		} else if (f->probe) {
			// W2WFP (w2wfp.md 29): the look found no voice: the update was the call that ended. (sm00Z: a two-slot
			// channel takes longer to read)
			if (elapsed(now, f->t_call, f->view.slot == 0xFF ? P25_FOLLOW_PROBE_MS : P25_FOLLOW_PROBE_SLOT_MS))
				leave(f, LEAVE_PROBE, now);
		} else if (f->plook) {
			// Scanner fork: priority: nothing better on the control channel: back to the call
			uint16_t look = c->prio_look_ms ? (c->prio_look_ms < P25_FOLLOW_PRIO_LOOK_MIN ? P25_FOLLOW_PRIO_LOOK_MIN :
							     c->prio_look_ms) : P25_FOLLOW_PRIO_LOOK_MS;
			if (elapsed(now, f->t_state, look)) {
				f->plook = false;
				f->t_plook = now;
				f->t_good = now;
				tune(f, f->view.voice_hz, P25_FOLLOW_TUNE_GROUP, f->view.tg);
			}
		} else if (plook_due(f, now)) {
			// Scanner fork: priority: a look back at the control channel for a call of a higher level
			f->plook = true;
			f->t_state = now;
			count(&f->view.prio_looks);
			tune(f, cc_hz(f, f->good), P25_FOLLOW_TUNE_CONTROL, 0);
		} else if (f->tdu_wait) {
			wait_tick(f, now);
		} else if (elapsed(now, f->t_good, c->voice_lost_ms ? c->voice_lost_ms : P25_FOLLOW_VOICE_LOST_MS)) {
			count(&f->view.voice_lost);
			// (terminators and no voice to the end: held for nobody, looked at again later)
			bool held = !f->voice_heard && elapsed(f->t_good, f->t_call, P25_FOLLOW_HANG_MS - P25_FOLLOW_HANG_LOST_MS);
			leave_as(f, held ? LEAVE_TERM : f->voice_heard ? LEAVE_OTHER : LEAVE_SILENT, held, now);
		} else if (elapsed(now, f->t_call, c->call_max_ms ? c->call_max_ms : P25_FOLLOW_CALL_MAX_MS)) {
			leave(f, LEAVE_OTHER, now);
		}
		break;
	default:
		break;
	}
	view_end(f);
}

void p25_follow_view(const p25_follow_t *f, p25_follow_view_t *out)
{
	uint8_t seq;

	do {
		seq = f->seq;
		*out = f->view;
	} while ((seq & 1) || seq != f->seq);
}

uint8_t p25_follow_can_talk(const p25_follow_view_t *v, uint8_t flags)
{
	if (!(flags & P25_FOLLOW_TX) || v->reg == P25_REG_NO_TX)
		return P25_TALK_OFF;
	if (v->state != P25_FOLLOW_CONTROL && v->state != P25_FOLLOW_VOICE)
		return P25_TALK_NO_CC;
	if (!(flags & P25_FOLLOW_NO_REG) && v->reg != P25_REG_READY)
		return P25_TALK_NOT_REG;
	return P25_TALK_OK;
}

void p25_follow_ptt(p25_follow_t *f, bool down, uint32_t now)
{
	if (f->view.state == P25_FOLLOW_OFF)
		return;
	view_begin(f);
	f->acc.ptt = down;
	if (!down) {
		// Released before the grant: the request is dropped (a grant that comes later is not taken)
		if (f->view.req != P25_REQ_TALK) {
			if (f->acc.pend == P25_ISP_GRP_V_REQ)
				acc_drop(f);
			f->view.req = P25_REQ_IDLE;
		}
	} else if (tx_on(f) && f->view.req != P25_REQ_TALK && f->view.req != P25_REQ_WAIT &&
		   f->view.req != P25_REQ_QUEUED && p25_follow_can_talk(&f->view, f->cfg->flags) == P25_TALK_OK) {
		f->view.req = P25_REQ_WAIT;
		f->view.deny_svc = 0xFF;
		acc_queue(f, P25_ISP_GRP_V_REQ, now, acc_rand(f, P25_ACC_GAP_MS));
		// Following a call (our group's in its hang time too): back to the control channel to ask there
		if (f->view.state == P25_FOLLOW_VOICE)
			leave(f, LEAVE_TERM, now);
	}
	view_end(f);
}

void p25_follow_talk_end(p25_follow_t *f, uint32_t now)
{
	if (f->view.req != P25_REQ_TALK)
		return;
	view_begin(f);
	f->view.req = P25_REQ_IDLE;
	if (f->view.state == P25_FOLLOW_VOICE)
		leave(f, LEAVE_TERM, now);
	view_end(f);
}

#endif
