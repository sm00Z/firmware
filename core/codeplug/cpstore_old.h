// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// What earlier firmware kept outside the codeplug store and the moved settings area, erased once nothing needs it
// (docs/spec/codeplug-store.md 9)
#ifndef RFOUNDRY_CPSTORE_OLD_H
#define RFOUNDRY_CPSTORE_OLD_H

#include <stdbool.h>

typedef enum {
	CPSTORE_OLD_NONE,	// nothing to erase, or it is done
	CPSTORE_OLD_WAIT,	// something is there, and is still needed: no store, or the settings aren't saved in their new place
	CPSTORE_OLD_CHECK,	// the store is being checked, every sector of it
	CPSTORE_OLD_ERASE,	// being erased
	CPSTORE_OLD_KEPT,	// the store has a sector that isn't as its CRC says: nothing is erased until the next start
} cpstore_old_t;

// One short step (a sector checked or erased) of the housekeeping task's, at most
cpstore_old_t cpstore_old_poll(void);
cpstore_old_t cpstore_old_state(void);

#endif
