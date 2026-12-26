// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 sm00Z (changes)
// sm00Z: P25 trunked systems, their control channels and their talk group policy, read and edited in the codeplug's
// settings area the way the CPS stores them (docs/spec/p25-codeplug.md 3). The radio's own editor uses it (Hub >
// Systems and Priorities; ui_svc.h ui_svc_trunk_*). Every call takes the storage lock through codeplug_kv_*
#ifndef RFOUNDRY_P25_SYS_EDIT_H
#define RFOUNDRY_P25_SYS_EDIT_H

#include <stdint.h>
#include <stdbool.h>
#include "config.h"
#include "codeplug/codeplug.h"

#define P25_SYS_CTL_MAX		250u	// control channels a system hunts (p25-codeplug.md 3.5)
#define P25_SYS_PRIO_MAX	256u	// talk groups with a priority or a lockout, per system

typedef struct {
	uint8_t num;		// the system's number (a channel's tag names it)
	uint8_t nctl;		// control channels
	uint8_t hold_s;		// hold after a call
	char name[CODEPLUG_NAME_LEN + 1];
} p25_sys_info_t;

typedef struct {
	uint16_t tg;
	uint8_t flags;		// P25_POLICY_PRIO (1 highest .. 3) | P25_POLICY_LOCKOUT
} p25_prio_item_t;

#if CONFIG_P25_TRUNK
// The numbers of the P25 trunked systems, in order: how many (at most max)
uint8_t p25_sys_numbers(uint8_t *num, uint8_t max);
// What io[0..n) say about the systems io[i].num names. For the few on a screen: a settings area is walked once for all
void p25_sys_info(p25_sys_info_t *io, uint8_t n);
// sys's control channels' receive frequencies in the hunt order, from number from on: how many (at most max). Each of
// these reads walks the settings area once, or in a store the system's own entries, so a page can show them without
// holding the UI task
uint8_t p25_sys_ctl(uint8_t sys, uint32_t *hz, uint8_t from, uint8_t max);
// The first one only, for the storage task, as the edits (p25_sys_ctl's list is the UI task's)
uint32_t p25_sys_first_ctl(uint8_t sys);
// sys's talk groups with a priority or a lockout, as stored (each once)
uint16_t p25_sys_prios(uint8_t sys, p25_prio_item_t *out, uint16_t max);
// The highest priority any system gives tg: 1-3, 0 none. For a call heard on a system that doesn't name it
uint8_t p25_sys_prio_any(uint16_t tg);
// The priority timings (CODEPLUG_KEY_SCAN_PRIO_TIMING): wait, check every (0xFFFF never), look; 0 the default
void p25_sys_timing(uint16_t t[3]);

// A new system numbered sys (free), listen only, any WACN, system ID and NAC
bool p25_sys_new(uint8_t sys, const char *name);
bool p25_sys_rename(uint8_t sys, const char *name);
bool p25_sys_hold(uint8_t sys, uint8_t hold_s);
// The system, its entries and secret, and its channels' tags (plain receive channels then)
bool p25_sys_delete(uint8_t sys);
// The edits below are refused for a system that isn't there.
// A control channel added last (none twice), removed, or hunted first (its frequency and the first's change places)
bool p25_sys_ctl_add(uint8_t sys, uint32_t hz);
bool p25_sys_ctl_del(uint8_t sys, uint8_t idx);
bool p25_sys_ctl_top(uint8_t sys, uint8_t idx);
// tg's flags in sys's policy (0: left out)
bool p25_sys_prio_set(uint8_t sys, uint16_t tg, uint8_t flags);
bool p25_sys_timing_set(const uint16_t t[3]);
// sm00Z: site memory (0, 1) and zone following (P25_ZF_*) as stored (CODEPLUG_KEY_SCAN_SITES), the defaults when not
void p25_sys_sites(uint8_t v[2]);
bool p25_sys_sites_set(const uint8_t v[2]);
#endif

#endif
