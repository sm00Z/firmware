// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The key functions of a listen-only radio (core/input/keyassign.c with CONFIG_RX_ONLY): what only a transmitter does
// isn't offered, and a slot that holds it already does the key's default job
#include <stdio.h>
#include "input/keyassign.h"

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

int main(void)
{
	static const uint8_t gone[] = { KEYFN_POWER, KEYFN_EMERGENCY, KEYFN_CALL_BACK, KEYFN_TONE_BURST };
	const keymap_entry_t base[] = { { 1, ACT_AB, ACT_USER_2, false, false, 0 } };
	const uint8_t side[] = { 1 };
	keymap_entry_t out[1];
	for (uint8_t i = 0; i < sizeof gone; i++) {
		uint16_t slots[KEYASSIGN_SLOTS] = { KEYASSIGN_MARKER, (uint16_t)(gone[i] | gone[i] << 8) };
		for (uint8_t hold = 0; hold < 2; hold++) {
			CHECK(!keyassign_allowed(gone[i], hold) && !keyassign_home_allowed(gone[i], hold));
			CHECK(keyassign_get(slots, 0, hold) == KEYFN_DEFAULT);
		}
		keyassign_build(base, 1, side, 1, slots, out);
		CHECK(out[0].short_action == ACT_AB && out[0].long_action == ACT_USER_2 && !out[0].raw_edges);
	}
	CHECK(keyassign_allowed(KEYFN_TALK_TARGET, false) && keyassign_allowed(KEYFN_MONITOR, false) && keyassign_allowed(KEYFN_SCAN, true));
	for (uint8_t hold = 0; hold < 2; hold++)	// (built with CONFIG_LATCH_KEYS)
		CHECK(keyassign_allowed(KEYFN_SCAN_SKIP, hold) && keyassign_allowed(KEYFN_MONITOR_TOGGLE, hold));
	printf("# keyassignRxTest: %d checks, %s\n", checks, failures ? "FAILED" : "PASSED");
	return failures != 0;
}
