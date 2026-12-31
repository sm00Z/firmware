// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 lyra XE1POC (changes)
// P25 conventional on a channel, the radio core's side (docs/spec/p25.md 7): the engine (core/p25/p25_engine.h) and
// the voice path (core/p25/p25Voice.h) on the memory they run in, the channel's P25 parameters, and a compact view
// for the radio view. radio_sm.c decides when P25 runs and keys the transmitter; nothing here keys it.
//
// The parameters come from radio_p25_params alone: a stored P25 channel's own (core/p25/p25_codeplug.h), else the RAM
// settings the debug link changes (radio_req_p25_settings), which the VFO and a mode changed for now run on.
#ifndef RADIO_P25_H
#define RADIO_P25_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "config.h"
#include "codeplug/codeplug.h"
#include "hal_audio.h"
#if CONFIG_P25_ALIAS
#include "p25/p25_lsd.h"
#endif

// The P25 settings (RAM only, reset at start-up). On a stored P25 channel only unit_id counts (a session override)
#define RADIO_P25_TA_AUTO	0	// talkaround: on a simplex channel (TX = RX), else off (a repeater)
#define RADIO_P25_TA_ON		1
#define RADIO_P25_TA_OFF	2
typedef struct {
	uint16_t rx_nac;	// P25_NAC_ANY (0xF7E): every NAC
	uint16_t tx_nac;
	uint16_t rx_tgid;	// 0: every call of the NAC (the normal squelch); else only this talk group and calls to us
	uint8_t talkaround;	// RADIO_P25_TA_*
	bool unit_call;		// PTT calls a unit (tx_dst), else the talk group tx_dst
	uint32_t tx_dst;	// talk group (16 bits) or unit (24 bits) PTT calls
	uint32_t unit_id;	// ours (24 bits); 0: the radio's DMR ID
} radio_p25_settings_t;

// view flags
#define RADIO_P25_ON		0x01u	// the engine runs on this channel
#define RADIO_P25_RX		0x02u	// a call is being received
#define RADIO_P25_PLAYED	0x04u	// ... and passes the squelch (its voice plays)
#define RADIO_P25_ENC		0x08u	// ... and is encrypted (not played)
#define RADIO_P25_UNIT		0x10u	// ... is a unit to unit call (dst is a unit, else a talk group)
#define RADIO_P25_LATE		0x20u	// ... was entered without its header
#define RADIO_P25_TALK_UNIT	0x40u	// PTT calls unit talk, else talk group talk (the settings' unit_call)
#define RADIO_P25_TRUNK_TX	0x80u	// a trunked channel whose transmit side is on (registration, PTT)

// On a trunked channel (CONFIG_P25_TRUNK, docs/spec/p25-trunking.md 7): what the follower does
#define RADIO_P25_TRUNK_OFF	0	// not a trunked channel, or not running
#define RADIO_P25_TRUNK_HUNT	1	// looking for the system's control channel
#define RADIO_P25_TRUNK_CONTROL	2	// on the control channel, waiting for a call it follows
#define RADIO_P25_TRUNK_VOICE	3	// on a voice channel, following a call (or talking on the one granted to us)

// Why PTT on a trunked channel did not get a voice channel (radio_p25_view_t.twhy, TXDENY_TRUNK)
enum {
	RADIO_P25T_WHY_NONE,
	RADIO_P25T_WHY_OFF,		// the transmit side is off (listen only, receive only, no unit ID or talk group)
	RADIO_P25T_WHY_NO_CC,		// no control channel held
	RADIO_P25T_WHY_NOT_REG,		// not registered and affiliated (yet, or denied)
	RADIO_P25T_WHY_DENIED,		// the system denied the request
	RADIO_P25T_WHY_NO_ANSWER,	// no grant came
	RADIO_P25T_WHY_NO_CHAN,		// granted on a channel this radio can't transmit on
};

// The radio view's part (radio_view_t.p25): the call heard now, or the last one
typedef struct {
	uint8_t flags;		// RADIO_P25_*
	uint8_t tx;		// air_tx_state_t of the engine
	bool tx_encrypted_ready;	// an active encrypted voice configuration has its key
	uint8_t enc_alg;	// air algorithm id of the received call
	uint16_t nac;
	uint16_t rx_nac;	// the NAC received (the settings' rx_nac; 0xF7E: any)
	uint8_t trunk;		// RADIO_P25_TRUNK_*
	uint8_t treg, treq;	// a trunked channel's registration and voice request (P25_REG_*, P25_REQ_* of p25_follow.h)
	uint8_t twhy;		// RADIO_P25T_WHY_* of the last PTT refused or request failed
	uint16_t tx_nac;	// the NAC configured for transmission
	uint32_t src;		// the caller's unit ID, 0 not known yet
	uint32_t dst;		// the talk group or the unit called
	uint32_t talk;		// what PTT calls (the settings' tx_dst): a talk group, or a unit with RADIO_P25_TALK_UNIT
	uint16_t solo;		// scanner fork: the talk group heard alone on a listen-only trunked channel, 0 none
	uint8_t rfss, site;	// scanner fork: the site held on a trunked channel (0xFF not heard yet)
	uint8_t prio;		// scanner fork: the followed call's priority, 1 highest to 3; 0 none
	bool emerg;		// sm00Z: the call heard has the emergency option
	bool surveying;		// scanner fork: roaming, looking at other sites
	bool no_site;		// sm00Z: kept to its own sites (radio_p25_own_sites), and none of them is received
	bool all;		// sm00Z: the trunked channel follows every talk group (its own setting, or radio_p25_trunk_all)
	// (one byte, where the fields around it left a gap: the view is copied several times over)
	uint8_t phase : 2;	// sm00Z: the P25 phase received, 1 or 2; 0 on a trunked channel between calls
	uint8_t p2 : 3;		// sm00Z: RADIO_P25_P2_FOLLOWING and up on a Phase 2 voice channel, else 0
	uint8_t refused : 3;	// sm00Z: P25_REFUSE_* of a call passed over a moment ago, on the control channel; 0 none
	uint16_t patch;		// sm00Z: the call is this patch's (supergroup ID); dst is then its Priority 1 talk group
	uint32_t hz;		// sm00Z: a trunked channel's frequency in use: the voice channel's in a call (trunk
				// RADIO_P25_TRUNK_VOICE), else the control channel's; 0 not known. The channel's rx_hz stays
#if CONFIG_P25_ALIAS
	// The caller's name as its low speed data said it (docs/spec/p25.md 4.2), "" none: the name of src, so empty
	// until src is known. Kept with the last call heard and cleared by the next, as src is
	char alias[P25_LSD_NAME_MAX + 1];
#endif
#if CONFIG_P25_GPS
	// Where the caller is, when its link control said (p25_lc_position, docs/spec/p25.md 4.1) and the call named its
	// caller (src), in 1e-7 degree. With our own position known, how far and which way (the radio core fills them,
	// as the DMR call's gps_*). The word has no speed, course or altitude
	bool pos_valid, pos_range;
	int32_t pos_lat, pos_lon;
	uint32_t pos_dist_m;
	uint16_t pos_bearing;	// degrees from north, from us to the caller
#endif
} radio_p25_view_t;

// Counters for the debug link (any task reads them; the radio task writes them while P25 runs)
typedef struct {
	uint32_t rx_calls, tx_calls, tx_filler;
	uint32_t units, voice, voice_bad, voice_bits, lc_fail, es_fail;	// the call layer's (p25_call_stats_t)
	uint32_t rx_chunks, tx_underruns, tx_syms;			// the session's
	uint32_t begins, begin_fails;	// engine starts, and the ones the provider refused (no provider, no fit)
	uint32_t mem_lent;		// starts that ran in memory lent by the vocoder
	// A trunked channel's: retunes the follower asked, the ones to a frequency the radio can't receive, units and
	// calls the follower missed because the radio task was inside it
	uint32_t trunk_retunes, trunk_untuned, trunk_skips;
	// Inbound bursts the follower asked: sent, and refused by the radio's transmit checks
	uint32_t trunk_bursts, trunk_burst_refused;
} radio_p25_stats_t;

#if CONFIG_P25
#include "p25/p25_engine.h"
#include "radio/radio_air.h"
#if CONFIG_P25_TRUNK
#include "p25/p25_follow.h"

// The follower's view as the radio task last copied it (any task reads it)
typedef struct {
	uint8_t seq;		// odd while it is written
	bool on;		// a trunked channel runs
	bool tx;		// ... with the transmit side on
	uint32_t retunes, untuned, skips, bursts, burst_refused;	// radio_p25_stats_t's trunk_*
	p25_follow_view_t v;
} radio_p25_trunk_view_t;
void radio_p25_trunk_view(radio_p25_trunk_view_t *out);
// sm00Z: on a voice channel now
bool radio_p25_trunk_in_call(void);
// Phase 2 (TDMA) voice channels on a trunked channel (radio_p25_view_t.p2, docs/spec/p25-phase2.md 7.2). On the
// control channel, a wanted call skipped lately and why (SKIPPED); on a Phase 2 voice channel, following its slot and
// what keeps it silent, if anything (FOLLOW)
enum {
	RADIO_P25_P2_NONE,
	RADIO_P25_P2_NOT_BUILT,		// skipped: the build has no Phase 2 receiver (CONFIG_P25_PHASE2)
	RADIO_P25_P2_MODEL,		// skipped: this radio model can't receive Phase 2
	RADIO_P25_P2_NO_CODEC,		// skipped: nothing plays its voice (no DMR codec)
	RADIO_P25_P2_FOLLOWING,		// on the slot
	RADIO_P25_P2_ENCRYPTED,		// ... an encrypted call (not played)
	RADIO_P25_P2_WEAK,		// ... too garbled to decode
	RADIO_P25_P2_NO_SEED,		// ... scrambled, the system's identity not known yet
};
uint8_t radio_p25_p2_able(void);
uint8_t radio_p25_p2_why(void);
// sm00Z: the receiver is on another site's control channel for a moment (P25_FOLLOW_LOOK_MS): its level isn't the held
// one's
bool radio_p25_trunk_looking(void);
// sm00Z: any task: trunked channels use the sites their system lists and no others (a system without a list, or with
// more than P25_CP_SITES_MAX, isn't limited), from now on
void radio_p25_own_sites(bool on);
// sm00Z: how long a trunked call's channel is kept for a reply (Settings > Listening > Wait for reply). Any task
// Off, the default, is about a channel with its own groups: one that follows every group never waits but after a simple terminator
// 2 was Off in v3.7.0's first test builds (and 0 2.5 s): it is still Off, so 2.5 s has a value none of them stored
enum { RADIO_P25_REPLY_OFF, RADIO_P25_REPLY_1_S, RADIO_P25_REPLY_OLD_OFF, RADIO_P25_REPLY_2_5_S, RADIO_P25_REPLY_COUNT };
void radio_p25_reply_wait(uint8_t wait);

// Transmitting on a trunked channel (radio task; docs/spec/p25-trunking.md 7). The follower's transmit side is on
bool radio_p25_trunk_tx(void);
// PTT pressed or released: pressed, RADIO_P25T_WHY_NONE when a voice request goes out, else why not
uint8_t radio_p25_trunk_ptt(bool down);
// After PTT: RADIO_P25T_WAIT while the request waits, GO when the grant is in and the receiver on the voice channel
// (*hz: where to transmit), FAIL when it won't come (the view's twhy says why)
enum { RADIO_P25T_WAIT, RADIO_P25T_GO, RADIO_P25T_FAIL };
uint8_t radio_p25_trunk_talk(uint32_t *hz);
// Our transmission on the granted channel is over (or never started): back to the control channel
void radio_p25_trunk_talk_end(void);
// An inbound burst the follower asked: its frequency, 0 none. start: the engine primes it (then key, go, as for a
// call); drop: the radio's transmit checks refused it
uint32_t radio_p25_trunk_burst_hz(void);
bool radio_p25_trunk_burst_start(void);
void radio_p25_trunk_burst_drop(void);
#endif

void radio_p25_init(const hal_audio_t *audio);	// the PCM stream the voice plays on
// The board's air interface can receive P25 (any task): what the UI offers P25 on
bool radio_p25_fits(void);
// A channel read from the codeplug, as the radio runs it: a live P25 conventional channel (kind 2), and with
// CONFIG_P25_TRUNK a trunked one (kind 3), becomes RADIO_MODE_P25 where the board runs P25 and its frequency allows a
// digital mode. False: left as read (parked)
bool radio_p25_take(channel_t *ch);
void radio_p25_settings(radio_p25_settings_t *out);	// any task
void radio_p25_set_settings(const radio_p25_settings_t *s);	// radio task (RREQ_P25_SET)

// The Quick menu's changes (RREQ_P25_SET with a mask): which fields radio_p25_set_quick takes. A stored channel's
// are its parameters for now; the VFO's are the RAM settings themselves
#define RADIO_P25_QUICK_NAC	0x01u	// the NAC (receive and transmit)
#define RADIO_P25_QUICK_TG	0x02u	// the talk group PTT calls
void radio_p25_set_quick(const radio_p25_settings_t *s, uint8_t mask, bool vfo);	// radio task
uint8_t radio_p25_quick_settings(radio_p25_settings_t *out);	// the mask in force, the values in out (any task)
void radio_p25_clear_quick(void);
// The engine's configuration for channel ch, stored at number (0: the VFO, or none): the one place P25 parameters come
// from. A live P25 channel's tag and record give them, else the settings. own_id: the radio's DMR ID, the last resort
// for our unit ID (after the settings' and the channel's, then the radio-wide P25 one)
void radio_p25_params(const channel_t *ch, uint16_t number, uint32_t own_id, p25_engine_cfg_t *cfg);
// The parameters in force, as settings (talkaround on or off): false when the engine isn't running. Any task: a read
// that crosses a change of channel may mix the two (diagnostics only)
bool radio_p25_in_force(radio_p25_settings_t *out);

// Radio task. begin: the board tuned in its digital mode, its DMR stack stopped. False: no memory, no provider or
// no fit (P25 then receives nothing and refuses PTT)
bool radio_p25_begin(const channel_t *ch, uint16_t number, uint32_t own_id);
void radio_p25_end(void);
bool radio_p25_running(void);
// The engine runs a trunked channel (P25T, CONFIG_P25_TRUNK): the follower tunes
// W2WFP (w2wfp.md 26): the talk groups a scan adds on a trunked channel (n 0: none). Radio task
#define RADIO_P25_TRUNK_GROUPS	512u	// sm00Z: in all: the RX group list, the lists the channel adds, and the scan's
#define RADIO_P25_SCAN_GROUPS	128u	// ... the scan's
#define RADIO_P25_PRIO_MAX	256u	// sm00Z: talk groups with a priority, in all three lists
#define RADIO_P25_LOCKOUT_MAX	128u	// scanner fork: talk groups locked out at once
// tags (NULL: every id): only the ids whose tag has mask's bits equal to tag
void radio_p25_trunk_scan(const uint16_t *ids, uint8_t n, const uint16_t *tags, uint16_t mask, uint16_t tag);
// Scanner fork: on a listen-only trunked channel, hear talk group tg alone (0: the channel's own following again);
// false when no listen-only trunked channel runs. Radio task. solo_tg: the one heard alone now, 0 none
bool radio_p25_trunk_solo(uint16_t tg);
// sm00Z: the trunked channel follows every talk group (true) or its own list (false) until it is left; a talk group
// heard alone keeps being heard alone, and this applies when it is let go. Radio task; false when not trunked
bool radio_p25_trunk_all(bool on);
uint16_t radio_p25_trunk_solo_tg(void);
// Scanner fork: lock a talk group out of every trunked channel until power off, or (locked already) follow it again;
// true: locked out now. Radio task. radio_p25_locked_out: any task (a read of a short list)
bool radio_p25_lockout_toggle(uint16_t tg);
bool radio_p25_locked_out(uint16_t tg);
bool radio_p25_trunked(void);
void radio_p25_retuned(void);
// The settings or the channel's parameters changed: the engine takes them (not while transmitting)
void radio_p25_apply(const channel_t *ch, uint16_t number, uint32_t own_id);
// Digital monitor (p25.md 7.5): while on, the squelch hears every NAC and every call, to any talk group or unit,
// whatever the channel or the settings say. Taken by the next begin or apply
void radio_p25_monitor(bool on);
// Every tick: the voice stream, the view and the counters. True when the view changed
bool radio_p25_poll(radio_p25_view_t *v);

// Transmit, as p25_engine.h
bool radio_p25_tx_prepare(void);
bool radio_p25_tx_go(void);
void radio_p25_tx_stop(void);
void radio_p25_tx_abort(void);
uint8_t radio_p25_tx_state(void);	// air_tx_state_t
void radio_p25_tx_clear(void);

void radio_p25_stats(radio_p25_stats_t *out);
// Scanner fork: data units the running engine decoded so far (0 when not running)
uint32_t radio_p25_units_live(void);
void radio_p25_reset_stats(void);

// The transmit side above as radio_sm.c drives every air-framed mode
extern const radio_air_ops_t radio_p25_air;
#if CONFIG_CALL_RECORD && CONFIG_IMBE
// sm00Z: the voice path's memory while P25 doesn't run, for a recording played on another channel. NULL while it does
#include "p25/p25Voice.h"
p25_voice_mem_t *radio_p25_voice_mem(void);
#endif
#if CONFIG_YSF
// sm00Z: what YSF runs in while P25 doesn't (one air mode at a time): the decoders' work and the modem's options, in the
// engine's and the follower's place. False while P25 runs
#include "air/air_softmodem.h"
#include "p25/p25Voice.h"
#include "ysf/ysf.h"
typedef struct {
	ysf_fec_work_t *work;
	air_softmodem_adapt_t *adapt;
} radio_p25_ysf_mem_t;
bool radio_p25_ysf_mem(radio_p25_ysf_mem_t *out);
// The voice path's memory for a VW call. The DMR vocoder may lend it: its voice path is stopped first. NULL while P25 runs
p25_voice_mem_t *radio_p25_vw_mem(void);
#endif
#if CONFIG_CALL_RECORD || !defined(HAL_VOCODER_LEND_BYTES)
// The memory P25 runs in while it doesn't (another air mode runs in it, or SSTV, one at a time): NULL while P25 runs
void *radio_p25_idle_mem(size_t *len);
#endif
#endif

#endif
