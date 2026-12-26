// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The codeplug store (docs/spec/codeplug-store.md): a codeplug as tables found through a header, in two copies of which
// the valid one with the higher sequence number is active. This is the storage alone: what a record's bytes mean is its
// reader's. Every call takes storage_lock
#ifndef RFOUNDRY_CPSTORE_H
#define RFOUNDRY_CPSTORE_H

#include <stdint.h>
#include <stdbool.h>

#define CPSTORE_MAGIC	0x53434652u	// bytes 52 46 43 53, "RFCS"
#define CPSTORE_VERSION	1u
#define CPSTORE_HDR	32u		// before the tables
#define CPSTORE_ENTRY	16u		// one table in the header
#define CPSTORE_SECTORS	512u		// most in one copy: SUMS is one sector, and the log's bitmap is on the stack

typedef enum {
	CPSTORE_SUMS = 1, CPSTORE_LOG, CPSTORE_CHANNELS, CPSTORE_CH_USED, CPSTORE_ZONES, CPSTORE_CONTACTS,
	CPSTORE_CONTACT_INDEX, CPSTORE_CONTACT_EDITED, CPSTORE_LISTS, CPSTORE_SYSTEMS, CPSTORE_ENTRIES,
	CPSTORE_SCANLISTS, CPSTORE_SETTINGS, CPSTORE_EEPROM, CPSTORE_REDO,
	CPSTORE_TYPES			// one past the last this firmware knows
} cpstore_type_t;

// Find the active copy in the two areas of size bytes at a and b. False: neither is valid
bool cpstore_open(uint32_t a, uint32_t b, uint32_t size);
bool cpstore_active(void);
uint32_t cpstore_seq(void);

// Records a table holds, 0 when the store has none
uint16_t cpstore_capacity(cpstore_type_t t);
// len bytes at off of record n (from 0). Bytes past the stored record's end read 0: a field a later format added.
// False past the capacity or when the flash can't be read
bool cpstore_read(cpstore_type_t t, uint16_t n, uint16_t off, void *buf, uint16_t len);
// Rewrite them, the record's other bytes kept, safe against a power cut. False (nothing written) when the record is too
// short for them, past the capacity, or for the tables the store keeps itself
bool cpstore_write(cpstore_type_t t, uint16_t n, uint16_t off, const void *buf, uint16_t len);
// The flash address of record n (a sector's records are together, a table's sectors too), 0 past the capacity
uint32_t cpstore_addr(cpstore_type_t t, uint16_t n);
// Whether addr is in the active copy
bool cpstore_holds(uint32_t addr);
// As cpstore_write, by address: inside one sector
bool cpstore_write_addr(uint32_t addr, const void *buf, uint32_t len);
// A sector of a table rewritten whole (addr its start, data STORAGE_SECTOR bytes, which may be the storage's shared
// buffer). *changed is set when it wasn't the same already
bool cpstore_put_sector(uint32_t addr, const uint8_t *data, bool *changed);
// Whether sector n of the active copy is as its CRCs say: true too for the sectors that have none
bool cpstore_sector_ok(uint16_t n);

// The contact index: the position of the first entry with a key >= key, and the entry at a position (false at the end)
#define CPSTORE_CONTACT_REC	30u	// in a contact: bit 0, its calls are recorded when only chosen ones are
#define CPSTORE_PRIVATE	0x80000000u	// in a key: a private contact's ID
uint16_t cpstore_index_find(uint32_t key);
bool cpstore_index_at(uint16_t pos, uint32_t *key, uint16_t *number);
// Contact number k (from 0) of those edited since the index was made; 0 at the end
uint16_t cpstore_edited(uint16_t k);

// A new codeplug, into the copy that isn't active. begin: that copy is no codeplug from here on. put: sector n, any
// order, read back. commit: header is sector 0's first bytes; every sector is checked against SUMS first, then the
// header is written with the next sequence number and the copy is active. False: the active copy is as it was
bool cpstore_new_begin(uint32_t a, uint32_t b, uint32_t size);
bool cpstore_new_put(uint16_t n, const uint8_t *data);
bool cpstore_new_commit(const uint8_t *header, uint16_t len);
// The commit in short steps, for a task that has other work: *at is 0 at the first call, and each call checks one sector.
// 0: call again. 1: the copy is active. -1: it failed, the active copy is as it was
int cpstore_new_step(const uint8_t *header, uint16_t len, uint16_t *at);
// The most bytes a header takes, its CRC included
#define CPSTORE_HEADER_MAX	(CPSTORE_HDR + 64u * CPSTORE_ENTRY + 4u)
// Sectors the active copy uses, its header's included. 0: none is active
uint16_t cpstore_used(void);
// The flash address of sector n of the active copy
uint32_t cpstore_sector_addr(uint32_t n);

#endif
