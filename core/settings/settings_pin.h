// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 lyra XE1POC (changes)
#ifndef SETTINGS_PIN_H
#define SETTINGS_PIN_H
#include <stdbool.h>
#include <stdint.h>
#include "config.h"
#include "settings.h"	// SETTINGS_LOCK_*

#define SETTINGS_PIN_DIGITS 6u
#define SETTINGS_PIN_LIMIT 1000000u

bool settings_pin_enabled(void);
bool settings_pin_matches(uint32_t pin);
uint8_t settings_startup_digits(void);
void settings_pin_set(uint32_t pin, uint32_t salt, uint8_t digits);
#if CONFIG_CODEPLUG_LOCK
// sm00Z: the codeplug password (docs/spec/codeplug-lock.md; the "CPS read PIN" of earlier builds): six digits over what
// SETTINGS_LOCK_* says. A computer that sends it (cps_fast.h CPSF_OP_PIN_READ) opens the radio's host services until none
// of them was used for SETTINGS_UNLOCK_MS
#define SETTINGS_UNLOCK_MS	60000u
bool settings_read_pin_enabled(void);
void settings_read_pin_set(uint32_t pin, uint32_t salt);
void settings_read_pin_clear(void);
bool settings_read_pin_matches(uint32_t pin);
bool settings_read_pin_available(void);
bool settings_read_pin_authorize(const uint8_t ascii[6], uint32_t now);
uint8_t settings_lock_what(void);		// SETTINGS_LOCK_READ, _WRITE or _BOTH; 0: no password
void settings_lock_cover(uint8_t what);
// A factory reset takes the codeplug along when the owner protected it: asked for, then done at the next start
bool settings_wipe_wanted(void);
bool settings_wipe_ask(void);			// false: it couldn't be saved
bool settings_wipe_pending(void);
bool settings_wipe_end(bool erased);
#else
static inline bool settings_read_pin_enabled(void) { return false; }
static inline bool settings_read_pin_available(void) { return false; }
static inline bool settings_read_pin_authorize(const uint8_t ascii[6], uint32_t now) { (void)ascii; (void)now; return false; }
#endif
void settings_pin_clear(void);
bool settings_pin_can_store(void);

void settings_pin_boot(void);
// Close programming temporarily while a user types a PIN, even in an authorized host session.
void settings_pin_prompt(bool on);
bool settings_programming_protected(void);
bool settings_programming_allowed(void);
// Whether a computer may do this now, SETTINGS_LOCK_* (0: ask what the radio is, or restart it: a firmware update). settings_programming_allowed():
// everything
bool settings_host_may(uint8_t what);
void settings_programming_protect(bool on);
void settings_programming_grant(bool on);
#endif
