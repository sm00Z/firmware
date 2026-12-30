// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The sm00Z Authors
// The PINs as the simulated screens see them (settings_pin.h), kept in RAM; settingsTest runs the real ones
#include "settings/settings_pin.h"
#include "hal_time.h"
#include "storage/storage.h"

static uint32_t start_pin, read_pin;
static uint8_t covers = SETTINGS_LOCK_BOTH;
static bool start_on, read_on, locked, granted;

bool settings_pin_enabled(void) { return start_on; }
bool settings_pin_matches(uint32_t pin) { return start_on && pin == start_pin; }
uint8_t settings_startup_digits(void) { return 4; }
void settings_pin_set(uint32_t pin, uint32_t salt, uint8_t digits) { (void)salt; (void)digits; start_pin = pin; start_on = true; }
void settings_pin_clear(void) { start_on = locked = granted = false; }
bool settings_read_pin_enabled(void) { return read_on; }
void settings_read_pin_set(uint32_t pin, uint32_t salt) { (void)salt; read_pin = pin; read_on = true; granted = false; }
void settings_read_pin_clear(void) { read_on = false; covers = SETTINGS_LOCK_BOTH; }
bool settings_read_pin_matches(uint32_t pin) { return read_on && pin == read_pin; }
bool settings_pin_can_store(void) { return true; }
void settings_pin_boot(void) { }
void settings_pin_prompt(bool on) { (void)on; }
bool settings_programming_protected(void) { return locked; }
bool settings_programming_allowed(void) { return (!locked && !read_on) || granted; }
uint8_t settings_lock_what(void) { return read_on ? covers : 0; }
void settings_lock_cover(uint8_t what) { covers = what; }
bool settings_wipe_wanted(void) { return read_on || locked; }
bool settings_wipe_pending(void) { return false; }
bool settings_wipe_end(bool erased) { return erased; }
bool storage_wipe(void (*step)(uint32_t done, uint32_t total)) { step(1, 1); return true; }
void settings_programming_protect(bool on) { locked = on; granted = false; }
void settings_programming_grant(bool on) { granted = on; }

// What the power-on prompt waits with: no flow runs it
void hal_delay_ms(uint32_t ms) { (void)ms; }
uint32_t hal_micros(void) { return 1u; }
