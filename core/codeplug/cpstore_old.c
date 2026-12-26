// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The old areas' release (cpstore_old.h). Three things are erased, in this order: the open-firmware codeplug's own sectors
// (codeplug_superseded: the images also hold the ID database and more, which stay), the old journal, the old settings
// ring. The ring holds a whole record until the end, which is how the next start knows that there is more to do, and that
// these places are still what earlier firmware left and not something newer
#include "codeplug/cpstore_old.h"
#include "codeplug/cpstore.h"
#include "codeplug/codeplug.h"
#include "settings/settings.h"
#include "storage/storage.h"

#define EE_SECTORS	16u	// the EEPROM image
#define FL_FIRST	0x7B000u	// the codeplug's part of the flash image, as codeplug_superseded has it
#define FL_SECTORS	20u
#define JR_SECTORS	2u

static cpstore_old_t state;
static bool looked;		// the old ring was looked at since the start
static uint16_t at;		// the next sector to check, or to erase
static uint32_t checked;	// codeplug_serial() when the check began

// Sector k of those to erase before the ring. False past the last one
static bool old_sector(const hal_flash_map_t *m, uint16_t k, uint32_t *addr)
{
	if (k < EE_SECTORS) {
		*addr = m->openfw_eeprom + k * STORAGE_SECTOR;
		return true;
	}
	k -= EE_SECTORS;
	if (k < FL_SECTORS) {
		*addr = m->openfw_flash + FL_FIRST + k * STORAGE_SECTOR;
		return true;
	}
	k -= FL_SECTORS;
	if (k < JR_SECTORS) {
		*addr = m->old_journal_addr + k * STORAGE_SECTOR;
		return true;
	}
	return false;
}

// The old ring's next sector to erase: one with no whole record while there is one, so the last to go has one
static bool ring_sector(const hal_flash_map_t *m, uint32_t *addr)
{
	bool any = false;
	for (uint32_t a = m->old_settings_addr; a < m->old_settings_addr + m->old_settings_size; a += STORAGE_SECTOR) {
		if (storage_blank(a, STORAGE_SECTOR)) {
			continue;
		}
		*addr = a;
		any = true;
		if (!storage_ring_held(a, STORAGE_SECTOR)) {
			return true;
		}
	}
	return any;
}

cpstore_old_t cpstore_old_state(void)
{
	return state;
}

cpstore_old_t cpstore_old_poll(void)
{
	const hal_flash_map_t *m = storage_map();
	if (m == NULL || m->old_settings_size == 0 || !storage_ready() || (looked && state == CPSTORE_OLD_NONE) ||
	    state == CPSTORE_OLD_KEPT) {
		return state;
	}
	if (!looked) {
		looked = true;
		state = storage_ring_held(m->old_settings_addr, m->old_settings_size) ? CPSTORE_OLD_WAIT : CPSTORE_OLD_NONE;
		return state;
	}
	storage_lock();
	if (!cpstore_active() || !settings_stored()) {
		if (state == CPSTORE_OLD_CHECK || !cpstore_active()) {
			state = CPSTORE_OLD_WAIT;
		}
	} else if (state == CPSTORE_OLD_WAIT) {
		state = CPSTORE_OLD_CHECK;
		at = 0;
		checked = codeplug_serial();
	} else if (state == CPSTORE_OLD_CHECK) {
		// Nothing is behind the store after this, so all of it has to be good first
		if (codeplug_serial() != checked) {
			state = CPSTORE_OLD_WAIT;	// changed meanwhile: from its start again
		} else if (at < cpstore_used()) {
			state = cpstore_sector_ok(at) ? CPSTORE_OLD_CHECK : CPSTORE_OLD_KEPT;
			at++;
		} else {
			state = CPSTORE_OLD_ERASE;
			at = 0;
		}
	} else {
		uint32_t a;
		bool ring = at >= EE_SECTORS + FL_SECTORS + JR_SECTORS;
		if (ring ? !ring_sector(m, &a) : !old_sector(m, at, &a)) {
			state = CPSTORE_OLD_NONE;
		} else if (ring || !storage_blank(a, STORAGE_SECTOR)) {
			if (!board.flash->erase(a) && ring) {
				state = CPSTORE_OLD_KEPT;	// a worn sector: not tried for ever
			}
		}
		at += at < 0xFFFFu;
	}
	storage_unlock();
	return state;
}
