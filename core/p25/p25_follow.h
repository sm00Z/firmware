// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// A P25 trunking follower (docs/spec/p25-trunking.md): it hunts for a system's control channel, holds it while its
// signaling decodes, and follows voice channel grants for the talk groups it is given, handing the voice channel to
// the conventional call layer (p25_engine.h) and coming back when the call ends. With the transmit side on
// (P25_FOLLOW_TX) it also registers, affiliates to its talk group and asks for a voice channel when PTT is pressed
// (docs/spec/p25-trunking.md 5). Build switch CONFIG_P25_TRUNK.
//
// Pure: no RTOS call, no blocking, no transmitter of its own. Time comes in as a millisecond tick on every call;
// tuning and inbound blocks go out through the caller's hooks. All calls come from one task (the provider's, where units arrive, is
// the natural one; tick it from there too), or under one lock. The state is one structure the caller places.
#ifndef RFOUNDRY_P25_FOLLOW_H
#define RFOUNDRY_P25_FOLLOW_H

#include <stdbool.h>
#include <stdint.h>

#include "../config.h"
#include "p25_tsbk.h"

#define P25_FOLLOW_WACN_ANY	0xFFFFFFu	// any value over 20 bits
#define P25_FOLLOW_SYSID_ANY	0xFFFFu		// any value over 12 bits
#define P25_FOLLOW_IDENS	16
#define P25_FOLLOW_LEARN	16		// control channels learned off air (secondary, adjacent sites); scanner fork: 16 (upstream 4)

// Timers, ms
#define P25_FOLLOW_DWELL_MS	600	// a control channel candidate with nothing decoded: the next
// sm00Z: the first pass of a hunt over more than QUICK_MIN candidates leaves one whose level stays under QUICK_DBM after
// QUICK_MS; when the pass finds nothing, every one gets its full dwell. Without level readings a pass is a full one
#define P25_FOLLOW_QUICK_MIN	4
#define P25_FOLLOW_QUICK_MS	160
#define P25_FOLLOW_QUICK_DBM	(-112)
#define P25_FOLLOW_ID_MS	4000	// ... with signaling but not yet the system's identity
#define P25_FOLLOW_CC_LOST_MS	3000	// nothing decoded on the control channel held: hunt again (RadioFoundry 34c479f2; was 1 s)
#define P25_FOLLOW_BACKOFF_MS	2000	// after a pass with no control channel, the wait on the first, doubled each pass
#define P25_FOLLOW_BACKOFF_MAX	30000
#define P25_FOLLOW_REGROUP_MS	20000	// sm00Z (RadioFoundry d290b8a5): a patch not announced again for this long ends
#define P25_FOLLOW_PATCHES	4	// sm00Z: patches and simulselects tracked at once
#define P25_FOLLOW_PATCH_P1	3	// sm00Z: only a patch with a member of this level (Priority 1) is followed
#define P25_FOLLOW_REJOIN_MS	1500	// after a call's terminator, its updates are not followed again for this long
#define P25_FOLLOW_REPLY_HANG_MS 1500	// W2WFP: a group call's simple terminator: stay this long for the reply on the same channel
// sm00Z (RadioFoundry 34c479f2): a site keeps a group's channel for the reply and sends terminators meanwhile: the radio
// stays while they come, HANG after the last voice or the hold if that is longer (every group followed: the hold alone),
// and leaves HANG_LOST after they stop
#define P25_FOLLOW_HANG_MS	2500
#define P25_FOLLOW_REPLY_NEVER	0xFFFFu	// cfg.reply_ms: no wait for a reply
#define P25_FOLLOW_HANG_LOST_MS	400
#define P25_FOLLOW_SILENT_MS	5000	// left while the site still held it for nobody: an update this soon gets a look only
#define P25_FOLLOW_PROBE_MS	400	// W2WFP: an update of a call just left: a look at its channel this long for voice
#define P25_FOLLOW_PROBE_SLOT_MS 600	// sm00Z: ... on a two-slot channel: a superframe (360 ms) and the retune
#define P25_FOLLOW_PROBE_GAP_MS	300	// ... and after a look that found none, the next no sooner than this (REJOIN once the
					// last voice is HANG ago and the site still holds the channel)
#define P25_FOLLOW_STALE_GAP_MS	1000	// sm00Z: a channel left quiet, not announced for this long, then again: a new call
#define P25_FOLLOW_VOICE_LOST_MS 1000	// defaults for the cfg's 0
#define P25_FOLLOW_CALL_MAX_MS	120000
// Scanner fork: roaming. Held on a control channel whose level stays under the threshold, the follower looks at the
// other candidates (programmed and learned) a short while each and moves to the strongest when it beats the one held
// by the margin; otherwise it goes back. Listen-only systems only (a transmitting radio stays where it registered)
#define P25_FOLLOW_ROAM_DBM	(-95)	// cfg.roam_dbm 0: this threshold; a positive roam_dbm turns roaming off
#define P25_FOLLOW_ROAM_WEAK_MS	4000	// under the threshold this long (the average): a survey
#define P25_FOLLOW_ROAM_GAP_MS	30000	// at least this long between surveys; doubled after each that found none better
#define P25_FOLLOW_ROAM_GAP_MAX	300000
#define P25_FOLLOW_ROAM_SETTLE_MS 80	// after a retune, before the level counts
#define P25_FOLLOW_ROAM_LOOK_MS	250	// on each candidate
// sm00Z: the first control channel found after begin, held for FIRST_MS, is compared with the others once, whatever its
// level: it was the first to answer, not the strongest
#define P25_FOLLOW_ROAM_FIRST_MS 1500
#define P25_FOLLOW_ROAM_MAX	6	// candidates one survey looks at (the next survey goes on from there)
#define P25_FOLLOW_ROAM_MARGIN	6	// dB over the held one's average to move
// sm00Z: while a control channel is held and no call is on, one other candidate is looked at now and then, whatever the
// level: a site lost for a moment is gone back to, a stronger one is found. Two looks in a row must be MARGIN better
#define P25_FOLLOW_LOOK_MS	25000	// between looks
#define P25_FOLLOW_LOOK_GOOD_MS	60000	// ... while the held one is at GOOD_DBM or more
#define P25_FOLLOW_LOOK_GOOD_DBM (-75)
#define P25_FOLLOW_LOOK_QUIET_MS 3000	// on the control channel at least this long before a look (a call's replies), and
					// before the second look at a better one
#define P25_FOLLOW_LOOK_HEARD_MS 500	// ... and one decoded this lately: a dropout is not made longer
#define P25_FOLLOW_LOST_MS	10000	// the control channel lost: looked at after this, doubled each time
#define P25_FOLLOW_LOST_MAX	300000
#define P25_FOLLOW_LOST_LOOKS	8	// ... and after this many, one lost later takes its place
#define P25_FOLLOW_NEAR		8	// the held site's neighbors, looked at before the rest of the list
#define P25_FOLLOW_BAD		4	// candidates moved to that weren't the system, left alone for BAD_MS
#define P25_FOLLOW_BAD_MS	600000
// Scanner fork: talk group priority (cfg.prio_*). On the control channel, a call below the top level waits this long
// for a better one (the best then followed); a top-level call is followed at once. On a call below the top level the
// follower looks back at the control channel every CHECK for LOOK, and moves to a call of a higher level found there
// sm00Z RC8: the least intrusive defaults: a lower call starts 150 ms after its grant (was 250), and a call below the top
// level is left for 250 ms every 5 s (was 350 every 3: 12 % of its audio, now 5 %). The codeplug may set each, the look
// from 50 ms
#define P25_FOLLOW_PRIO_WINDOW_MS 150
#define P25_FOLLOW_PRIO_CHECK_MS 5000
#define P25_FOLLOW_PRIO_LOOK_MS	250
#define P25_FOLLOW_PRIO_REPLY_MS 1250	// sm00Z: waiting for a reply below the top level: the first look back, and the next ones
#define P25_FOLLOW_PRIO_LOOK_MIN 50	// the shortest look a codeplug may set (a shorter one reads as this)
#define P25_FOLLOW_PRIO_NEVER	0xFFFFu	// prio_check_ms: never look back

// p25_follow_cfg_t.flags
#define P25_FOLLOW_SKIP_ENC	0x01	// grants and calls marked encrypted are not followed
#define P25_FOLLOW_PLAN_ONLY	0x02	// only the programmed identifier plan: identifiers off air are not learned
#define P25_FOLLOW_ALL_GROUPS	0x04	// every talk group of the system
#define P25_FOLLOW_NO_UNIT	0x08	// unit to unit calls to or from unit_id are not followed
#define P25_FOLLOW_TX		0x10	// the transmit side: register, affiliate, ask for voice channels (unit_id set)
#define P25_FOLLOW_NO_REG	0x20	// ... without registering or affiliating: PTT asks at once
// Scanner: a candidate is held on the first block of the right NAC without waiting for the network or RFSS status
// that carries its identity (some sites send those mostly as multi-block packets, which are not decoded), as an
// identity of any is. An identity heard that differs (network status: WACN or system; RFSS status: system) refuses
// the candidate, or sends the follower hunting once held. Listen-only systems only: registering needs the identity
#define P25_FOLLOW_ID_LENIENT	0x40
// sm00Z: only the sites of cfg.sites: the control channels programmed alone are tried, none learned or remembered, and
// one is held once it names one of those sites (sites reuse frequencies). May change while running: p25_follow_own_changed
#define P25_FOLLOW_OWN_SITES	0x80

// Access timers, ms (docs/spec/p25-trunking.md 5)
#define P25_ACC_SITE_MS		2000	// on a control channel without its site's identity yet: register anyway
#define P25_ACC_ANSWER_MS	1000	// an inbound block without an answer: sent again
#define P25_ACC_TRIES		3	// sends of one request
#define P25_ACC_GAP_MS		100	// a resend waits this much plus up to P25_ACC_GAP_MS x 3 at random
#define P25_ACC_BUSY_MS		20	// the inbound channel busy: look again after this plus up to 3 times it
#define P25_ACC_RETRY_MS	10000	// registration unanswered: the wait before the next round, doubled each round
#define P25_ACC_RETRY_MAX	60000
#define P25_ACC_QUEUE_MS	10000	// a queued voice request: the longest wait for its grant
#define P25_ACC_TALK_MAX_MS	(P25_FOLLOW_CALL_MAX_MS + 10000)	// on our voice channel at most without the end

// A control channel to hunt: its receive frequency, or its channel number through the identifier table
typedef struct {
	uint32_t hz;		// 0: from chan
	uint32_t tx_hz;		// the inbound frequency; 0: hz (or chan's) plus the identifier's transmit offset
	uint16_t chan;		// identifier << 12 | channel; 0 none
	uint8_t site;		// for the view (0xFF none)
} p25_follow_cc_t;

// A programmed channel identifier
typedef struct {
	uint32_t base_hz;
	uint32_t spacing_hz;	// a multiple of 5 Hz, at most 327675
	int32_t tx_off_hz;	// the subscriber's transmit frequency minus its receive frequency
	uint8_t slots;		// channels per carrier (TDMA), 0 or 1 = FDMA
	bool tdma;		// not playable here: grants on it are refused
} p25_follow_iden_t;

#define P25_FOLLOW_CC_NONE	0xFFFFu	// no control channel (an index)

typedef struct {
	uint32_t wacn;		// P25_FOLLOW_WACN_ANY: any
	uint16_t sysid;		// P25_FOLLOW_SYSID_ANY: any
	uint16_t nac;		// of the control channel; P25_NAC_ANY: any
	uint8_t flags;		// P25_FOLLOW_*
	uint32_t unit_id;	// ours; 0 none
	uint16_t talk_group;	// 0 none
	uint16_t ngroups;	// more talk groups followed
	const uint16_t *groups;
	uint8_t ncc;		// control channels in hunt order, the first the primary
	const p25_follow_cc_t *cc;
	const uint32_t *more;	// sm00Z: then nmore more of them, by their receive frequency alone
	uint8_t nmore;
	uint8_t nown;		// sm00Z: how many of more, the first ones, are programmed (the others are remembered)
	uint8_t nsites;		// ... and the system's sites, RFSS and site each; 0 not known (P25_FOLLOW_OWN_SITES does nothing)
	const uint8_t (*sites)[2];
	uint16_t iden_set;	// bit n: iden[n] is programmed
	const p25_follow_iden_t *iden;	// P25_FOLLOW_IDENS entries when iden_set
	uint32_t hold_ms;	// after a followed group call's last voice only its talk group is followed for this long, on its
	uint16_t reply_ms;	// sm00Z: the wait for a reply in place of P25_FOLLOW_HANG_MS (0: that). May change while running
				// voice channel while terminators come; 0 none
	uint32_t voice_lost_ms;	// no voice for this long on a voice channel: back; 0 default
	uint32_t call_max_ms;	// on a voice channel at most; 0 default
	uint32_t fallback_ms;	// no control channel for this long: the fallback hook; 0 never
	int8_t roam_dbm;	// scanner fork: roaming threshold, dBm; 0 P25_FOLLOW_ROAM_DBM, positive off
	// Scanner fork: talk group priorities: prio_tg[i] has level prio_lv[i] (1 lowest; a talk group not listed: 0);
	// prio_max the highest level given. nprio 0: no priorities (calls followed in the order they come)
	const uint16_t *prio_tg;
	const uint8_t *prio_lv;
	uint16_t nprio;
	uint8_t prio_max;
	// Scanner fork: the priority timings (codeplug key 0x8102); 0: the P25_FOLLOW_PRIO_* default. check_ms
	// P25_FOLLOW_PRIO_NEVER: no look back from a call (a lower call then plays to its end)
	uint16_t prio_window_ms, prio_check_ms, prio_look_ms;
	// Scanner fork: talk groups locked out (never followed, whatever else wants them)
	const uint16_t *lockout;
	uint8_t nlockout;
	bool phase2;		// the caller receives two-slot (Phase 2) voice channels: their grants are followed
				// (view.slot says which slot), else refused (P25_REFUSE_TDMA)
} p25_follow_cfg_t;

// Tune: a control channel (id 0), a group call (id = talk group), a unit to unit call (id = the called unit), or the
// voice channel granted to us (id = talk group; view.talk_hz is where we transmit)
enum { P25_FOLLOW_TUNE_CONTROL, P25_FOLLOW_TUNE_GROUP, P25_FOLLOW_TUNE_UNIT, P25_FOLLOW_TUNE_TALK };

typedef struct {
	// Retune the receiver to hz. Units still in the pipe are of the old channel: call p25_follow_retuned once the
	// receiver is on the new one (from inside the hook too, if the caller retunes at once). On a voice channel the
	// caller sets the engine's selective squelch to id for a group call
	void (*tune)(uint32_t hz, uint8_t what, uint32_t id, void *ctx);
	// No control channel for cfg.fallback_ms: the caller may move to its fallback channel (once per loss)
	void (*fallback)(void *ctx);
	// Send blk (a sealed inbound block) on hz, the control channel's inbound frequency, as soon as it can, then
	// receive on the control channel again. False: it can't transmit now (counted; the request is sent again later)
	bool (*send)(uint32_t hz, const uint8_t blk[P25_TSBK_BYTES], void *ctx);
	// sm00Z: a site's control channel known by its own frequency (docs/spec/p25-sites.md): the one held (here, dbm its
	// level, 0 not measured yet), or one it names. Often, and the same again and again. NULL: nobody asks
	void (*site)(uint32_t wacn, uint16_t sysid, uint8_t rfss, uint8_t site, uint32_t hz, int16_t dbm, bool here, void *ctx);
	// The receiver tunes to hz. No control channel or call elsewhere is asked for (RadioFoundry 053c64b3). NULL: any
	bool (*tunes)(uint32_t hz);
} p25_follow_hooks_t;

enum { P25_FOLLOW_OFF, P25_FOLLOW_HUNT, P25_FOLLOW_CONTROL, P25_FOLLOW_VOICE };
// Why the last grant we wanted was not followed
enum {
	P25_REFUSE_NONE,
	P25_REFUSE_ENC,		// encrypted, and cfg says skip
	P25_REFUSE_TDMA,	// a two-slot (TDMA) voice channel: not playable here
	P25_REFUSE_NO_IDEN,	// its channel identifier is not known (yet)
	P25_REFUSE_NO_TUNE,	// the receiver doesn't tune to its frequency
};
// Registration and affiliation (view.reg)
enum {
	P25_REG_OFF,		// the transmit side is off, or P25_FOLLOW_NO_REG
	P25_REG_IDLE,		// to register once a control channel is held
	P25_REG_WAIT,		// registration sent, waiting for the answer
	P25_REG_AFF,		// registered; affiliation sent, waiting
	P25_REG_READY,		// registered and affiliated (or no group to affiliate)
	P25_REG_DENIED,		// the system denied or refused registration or affiliation (deny_* say why)
	P25_REG_RETRY,		// no answer, or a failure: tried again later
	P25_REG_NO_TX,		// no inbound frequency for this control channel
};
// A voice request (view.req)
enum {
	P25_REQ_IDLE,
	P25_REQ_WAIT,		// sent (or to be sent), waiting for the grant
	P25_REQ_QUEUED,		// the system queued it
	P25_REQ_TALK,		// granted: on our voice channel
	P25_REQ_DENIED,		// denied (deny_* say why)
	P25_REQ_TIMEOUT,	// no answer, or queued too long
	P25_REQ_NO_CHAN,	// granted on a channel we can't use (unknown identifier, TDMA, no transmit frequency)
};
// p25_follow_can_talk
enum { P25_TALK_OK, P25_TALK_OFF, P25_TALK_NO_CC, P25_TALK_NOT_REG };

typedef struct {
	uint8_t state;		// P25_FOLLOW_*
	uint16_t cc;		// the control channel tried or held: index into cfg.cc, cfg.more, then the learned ones
	bool fallback;		// the fallback was reported for this loss
	uint8_t refused;	// P25_REFUSE_* of the last grant not followed
	uint16_t refused_tg;
	uint16_t nac;		// of the control channel held
	uint32_t wacn;		// 0xFFFFFFFF until heard
	uint16_t sysid;		// 0xFFFF until heard
	uint8_t rfss, site;	// 0xFF until heard
	uint32_t cc_hz, voice_hz;
	// The call followed (now, or last)
	bool unit_call, enc;
	bool clear;		// the grant's service options say it isn't encrypted (its first talker; updates carry none)
	uint16_t tg;
	uint32_t src, dst;
	uint16_t idens;		// bit n: identifier n known (programmed or learned)
	uint8_t learned;	// control channels learned
	uint8_t mbt_op;		// the last multi-block trunking opcode
	uint32_t blocks, crc_fail;
	uint16_t mfr, mbt, pdu_other, grants, follows, enc_skip, tdma, no_iden, wrong_sys, hunts, cc_lost, voice_lost,
		 wrong_call;
	uint8_t op[P25_OPCODES];	// blocks of the standard's table by opcode (saturating at 255)
	// The transmit side
	uint8_t reg, req;	// P25_REG_*, P25_REQ_*
	uint8_t deny_svc;	// the last denial: the opcode of the request it answered (0xFF none)
	uint8_t deny_reason;	// ... its reason code (a registration's or affiliation's: its answer value)
	uint16_t aff_tg;	// the talk group affiliated, 0 none
	uint32_t talk_hz;	// our voice channel's transmit frequency
	uint8_t reg_tx, reg_ok, aff_tx, aff_ok, req_tx, req_grant, denials, queued, timeouts, send_fail, inb_busy;
	// Scanner fork: roaming
	int16_t rssi;		// the held control channel's level, averaged; 0 not known
	uint16_t surveys, roams;	// looks at the other candidates, and moves to one of them
	uint16_t looks;		// sm00Z: single looks while held (not shown as surveying)
	bool looking;		// sm00Z: one is on, or its level still settles: the receiver's level isn't the held one's
	bool surveying;
	bool no_site;		// sm00Z: hunting for its own sites alone, and every one was tried
	// Scanner fork: priority
	uint8_t prio_lv;	// the level of the call followed now (0 none)
	uint16_t prio_waits, prio_looks, prio_jumps;	// calls held back for a better one, looks back, moves to a higher one
	// Scanner fork: emergency calls followed (a grant's service options, or the call's link control): each one
	// counts emerg_serial up once; the last one's talk group and caller
	uint16_t emerg_serial, emerg_tg;
	uint32_t emerg_src;
#if CONFIG_ALERTS
	// sm00Z: the same for one the site announced and the radio doesn't follow: another talk group's, or encrypted
	uint32_t other_src;
	uint16_t other_serial, other_tg;
#endif
	// sm00Z (RadioFoundry d290b8a5): the call followed is a patch's or a simulselect's (supergroup patch_sg) for
	// patch_tg, its Priority 1 member; 0 none
	uint16_t patch_sg, patch_tg;
	uint8_t slot;		// the voice channel's slot on a two-slot carrier; 0xFF a one-slot channel, or none
} p25_follow_view_t;

typedef struct {
	uint32_t base_hz;
	uint16_t spacing5;	// x 5 Hz
	int16_t tx_off;		// x 250 kHz, or with IDEN_OFF_STEP x the spacing
	uint8_t slots;
	uint8_t flags;		// IDEN_xxx in p25_follow.c
} p25_follow_iden_e;

// sm00Z (RadioFoundry d290b8a5, receive only): a patch or simulselect announced on the control channel (TIA-102.AABH):
// supergroup sg, with member, a Priority 1 talk group not locked out. opts: MFID A4's options (bits 0-4 the sequence
// number, 0x80 simulselect), 0 for MFID 90's. t: announced last (or the control channel came back)
typedef struct {
	uint32_t t;
	uint16_t sg, member;
	uint8_t opts;
} p25_follow_patch_t;

// The transmit side's state
typedef struct {
	uint32_t t_next;	// the pending block goes at or after this
	uint32_t t_sent;	// the pending block went (its answer timer), or the queued answer came
	uint32_t t_cc;		// the control channel was taken
	uint32_t backoff;	// registration rounds, ms
	uint32_t rng;
	uint8_t pend;		// the inbound opcode waiting to go or for its answer, 0xFF none
	uint8_t tries;
	bool sent;		// pend went: waiting for its answer
	bool heard;		// a block decoded since the last tune
	bool site_heard;	// the site's identity heard on the control channel held
	bool busy;		// the last outbound status symbol said the inbound channel is busy
	bool ptt;		// PTT is held
	uint16_t talk_ch;	// our granted channel
	uint16_t cc_chan;	// the control channel's own number, from its broadcasts
	uint8_t reg_rfss, reg_site;	// where registration was accepted
	uint16_t reg_sysid;
} p25_follow_acc_t;

typedef struct {
	const p25_follow_cfg_t *cfg;		// the caller's, kept until p25_follow_end
	const p25_follow_hooks_t *hooks;
	void *ctx;
	uint32_t t_state;	// the step in hand began (a dwell, an identity wait, a backoff)
	uint32_t t_good;	// the last block decoded on the control channel, or the last voice unit
	uint32_t t_nocc;	// no control channel since
	uint32_t t_call;	// on the voice channel since
	uint32_t t_hold;	// the talk group hold began: about the last voice of the group call left last
	uint32_t t_left;	// left a call on its terminator; W2WFP: while tdu_wait, when the first terminator came
	uint32_t backoff;	// ms
	uint16_t hold_tg, left_tg, left_ch;
	uint16_t learn[P25_FOLLOW_LEARN];
	uint8_t nlearn;
	uint16_t good;		// the last control channel that answered, P25_FOLLOW_CC_NONE none
	uint16_t tried;		// candidates tried in this pass
	uint8_t phase;		// in a hunt: dwell, identity wait, backoff
	bool left_enc;		// left_ch / left_tg is an encrypted call skipped
	// W2WFP, one byte (the follower's size is budgeted):
	bool tdu_wait : 1;	// a group call's terminator heard: waiting there for the reply or the release (sm00Z: t_good
				// is when the last one came)
	bool tdu_plain : 1;	// sm00Z: ... and the last one was a simple one, which a site may send once and stop
	bool new_src : 1;	// sm00Z: an over ended here: the next talker named replaces view.src
	struct p25_follow_quiet {
		uint32_t src, t;	// who was heard there last (0 unknown); when it was left
		uint32_t heard;		// its last announcement, or the way back to the control channel
		uint16_t ch, tg;	// 0: none
		uint8_t n;		// looks since that found no voice
	} quiet[4];			// sm00Z: channels left with nobody talking: a site may go on announcing their calls
	struct {
		uint32_t src;
		uint16_t ch, tg;
		uint8_t op, svc;
		bool has_svc;
	} old;				// sm00Z: a look put off to the end of the message it came in (old_kept)
	bool in_unit : 1, old_kept : 1, old_go : 1;
	bool left_silent : 1;	// sm00Z: left_ch was left while the site still held it with terminators, for nobody
	bool probe : 1;		// on left_ch for a look (an update of the call just left), no voice yet
	bool probed : 1;	// the last look found none (t_left: when it came back)
	bool voice_heard : 1;	// sm00Z (XE1POC 0e9d40d, a28024e): a header or voice unit decoded on the channel granted
	bool left_wrong : 1;	// sm00Z (RadioFoundry d290b8a5): left_ch / left_tg carried another call than granted
	bool tuning;		// a tune was asked: units are of the old channel until p25_follow_retuned
	bool have_id;		// the candidate's system identity matched
	// Scanner fork: roaming (p25_follow_rssi) and the site whose neighbors were learned
	bool surveying, rssi_have, site_known;
	bool quick, first;	// sm00Z: a hunt's quick pass; no control channel compared with the others since begin
	uint16_t sv_home, sv_cur, sv_best, sv_next;
	uint8_t sv_n;
	int16_t rssi_avg, sv_peak, sv_best_dbm;
	uint32_t t_weak, t_roam, roam_gap;
	// sm00Z: the looks while held. look: the survey in hand is one; again: a better one to look at a second time; ret:
	// where a move goes back to when its candidate isn't the system (until its identity is heard)
	bool look, sv_first;	// sv_first: the survey in hand is the one after begin
	uint8_t nnear, near_n, look_n, lost_n, nbad;
	uint16_t again, ret, sweep, near[P25_FOLLOW_NEAR];
	uint32_t t_look, t_lost, lost_gap, lost_hz, t_bad, bad[P25_FOLLOW_BAD];
	uint8_t at_rfss, at_site;
	// Scanner fork: priority. A call held back on the control channel (pend), and the look back from a call (plook)
	bool pend, plook, prio_go, pend_has_svc;
	uint8_t pend_lv, pend_op, pend_svc, cur_lv;
	uint16_t pend_ch, pend_tg;
	uint32_t pend_src, t_pend, t_plook;
	p25_follow_patch_t patch[P25_FOLLOW_PATCHES];	// sm00Z: sg 0 unused
	volatile uint8_t seq;	// odd while view is written
	p25_follow_acc_t acc;
	p25_follow_iden_e iden[P25_FOLLOW_IDENS];
	p25_follow_view_t view;
} p25_follow_t;

// Begin hunting (the first tune is asked from here). cfg and hooks stay the caller's until end
void p25_follow_begin(p25_follow_t *f, const p25_follow_cfg_t *cfg, const p25_follow_hooks_t *hooks, void *ctx,
		      uint32_t now);
void p25_follow_end(p25_follow_t *f);
// The receiver is on the frequency of the last tune
void p25_follow_retuned(p25_follow_t *f, uint32_t now);
// A unit the receiver took (p25_engine_hooks_t.rx_unit), and a call's fields (rx_call)
void p25_follow_unit(p25_follow_t *f, const p25_rx_unit_t *u, uint32_t now);
void p25_follow_call(p25_follow_t *f, const p25_call_t *c, uint32_t now);
// sm00Z (RadioFoundry d290b8a5): on a member's call during its simulselect, the supergroup its link control may carry
// instead (the engine's rx_alias); 0 none
uint16_t p25_follow_alias(const p25_follow_t *f);
// What the caller's two-slot receiver heard on the slot followed (cfg.phase2): voice (keeps the call; src, when not 0,
// the talker), nobody talking (MAC_END_PTT, MAC_HANGTIME: as a terminator, each time the slot says so), the slot free
// (MAC_IDLE: as a terminator that releases the channel) or an encrypted call (skipped as P25_FOLLOW_SKIP_ENC says)
enum { P25_FOLLOW_SLOT_VOICE, P25_FOLLOW_SLOT_END, P25_FOLLOW_SLOT_FREE, P25_FOLLOW_SLOT_ENC };
void p25_follow_slot(p25_follow_t *f, uint8_t ev, uint32_t src, uint32_t now);
// One block whose CRC held, from a control channel of this NAC (p25_follow_unit calls it for each)
void p25_follow_tsbk(p25_follow_t *f, const uint8_t blk[P25_TSBK_BYTES], uint16_t nac, uint32_t now);
// Timers: call at least every 100 ms
void p25_follow_tick(p25_follow_t *f, uint32_t now);
// Scanner fork: cfg.lockout changed: a call followed now of a talk group locked out is left
void p25_follow_lockout_changed(p25_follow_t *f, uint32_t now);
// sm00Z: P25_FOLLOW_OWN_SITES was set or cleared in cfg.flags: another site's control channel or call is left
void p25_follow_own_changed(p25_follow_t *f, uint32_t now);
// Scanner fork: the receiver's level now (dBm), for roaming: call it as often as the radio reads it (every tick)
void p25_follow_rssi(p25_follow_t *f, int16_t dbm, uint32_t now);
// A copy of the view for another task
void p25_follow_view(const p25_follow_t *f, p25_follow_view_t *out);

// ── The transmit side (cfg.flags P25_FOLLOW_TX) ──
// Whether PTT can ask for a voice channel now, from a view: P25_TALK_*
uint8_t p25_follow_can_talk(const p25_follow_view_t *v, uint8_t flags);
// PTT pressed (down) or released. Pressed: a voice request for cfg.talk_group goes out (from the control channel; on
// a voice channel the follower goes back first); its grant to us tunes P25_FOLLOW_TUNE_TALK and sets view.req to
// P25_REQ_TALK. Released before the grant: the request is dropped
void p25_follow_ptt(p25_follow_t *f, bool down, uint32_t now);
// Our transmission on the granted channel ended (its terminator went out, or it was cut): back to the control channel
void p25_follow_talk_end(p25_follow_t *f, uint32_t now);

#endif
