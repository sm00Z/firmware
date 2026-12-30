// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Touch tones in AMBE+2 voice frames (ambe_digits.h)
#include "ambe_digits.h"
#include "config.h"

#if CONFIG_DTMF_VOICE
#include <string.h>

static uint8_t field(const uint8_t *bits, uint8_t from, uint8_t n)
{
	uint8_t v = 0;
	for (uint8_t i = 0; i < n; i++) {
		v = (uint8_t)(v << 1 | (bits[from + i] & 1u));
	}
	return v;
}

char ambe_digit(const uint8_t *bits)
{
	static const char digit[16] = { '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'A', 'B', 'C', 'D', '*', '#' };
	uint8_t tone = field(bits, 12, 8);
	if (field(bits, 0, 6) != 63u || (tone & 0xF0u) != 128u || field(bits, 20, 4) != 8u) {
		return 0;
	}
	return digit[tone & 15u];
}

void ambe_digits_reset(ambe_digits_t *d)
{
	memset(d, 0, sizeof *d);
}

bool ambe_digits_frame(ambe_digits_t *d, const uint8_t *bits)
{
	if (bits != NULL) {
		char c = ambe_digit(bits);
		if (c != 0 && c != d->held) {
			if (d->len < AMBE_DIGITS_MAX) {
				d->str[d->len++] = c;
			} else {
				d->str[0] = '?';	// longer than any code: it must not page the one it starts with
			}
		}
		d->held = c;
		if (c != 0) {
			d->idle = 0;
			return false;
		}
	}
	return d->len != 0 && ++d->idle >= AMBE_DIGITS_END;
}
#endif
