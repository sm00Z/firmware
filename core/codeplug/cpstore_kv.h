// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The settings keys (codeplug_kv.h) of a codeplug in the store (cpstore.h): keys with a table of their own (systems,
// their entries and secrets, channel tags, scan lists, what is kept per contact) read and written in it, the others in
// the settings areas. codeplug_kv.c calls these while a store is active, so its callers don't know which is stored.
// Under storage_lock
#ifndef RFOUNDRY_CPSTORE_KV_H
#define RFOUNDRY_CPSTORE_KV_H

#include "codeplug/codeplug_kv.h"

// As codeplug_kv_next, the value from skip bytes on. A walk over a range inside one family gives its records by
// number; a wider one passes over the families with a table
int cpstore_kv_next(codeplug_kv_cursor_t *c, uint16_t *key, void *buf, uint16_t max, uint16_t skip);
// The entry of system after entry *at (-1: its first), by its chain: its value's length, -1 at the end
int cpstore_kv_system_entry(int *at, uint8_t system, void *buf, uint16_t max);
// As codeplug_kv_write. *changed: something was written
bool cpstore_kv_write(const codeplug_kv_op_t *ops, uint8_t n, bool *changed);
// After every cpstore_open, before any read here: finish a batch that a power cut interrupted, find the settings
void cpstore_kv_resume(void);

// codeplug_kv.c's: apply n ops to the area held in b
bool codeplug_kv_edit(uint8_t *b, const codeplug_kv_op_t *ops, uint8_t n, bool *changed);

#endif
