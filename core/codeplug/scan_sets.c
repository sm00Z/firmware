// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
#include "config.h"
#if CONFIG_SCAN_ZONES
#include <string.h>
#include "codeplug/scan_sets.h"
#include "codeplug/codeplug_kv.h"

#define KEY(set)	((uint16_t)(CODEPLUG_KEY_SCAN_SET + (set) - 1u))
#define BYTES		(SCAN_SET_NAME_LEN + 4u * SCAN_SET_ZONES)

uint8_t scan_set_used(void)
{
	uint8_t v = 0;
	return codeplug_kv_get(CODEPLUG_KEY_SCAN_SET_USED, &v, 1) >= 1 && v <= SCAN_SETS ? v : 0;
}

bool scan_set_use(uint8_t set)
{
	return set == 0 ? codeplug_kv_remove(CODEPLUG_KEY_SCAN_SET_USED) :
		set <= SCAN_SETS && codeplug_kv_set(CODEPLUG_KEY_SCAN_SET_USED, &set, 1);
}

static uint32_t rd(const uint8_t *b) { return b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }

static void wr(uint8_t *b, uint32_t v)
{
	for (uint8_t i = 0; i < 4; i++)
		b[i] = (uint8_t)(v >> (8u * i));
}

uint8_t scan_set_zones(uint8_t set, uint32_t *h, uint8_t max)
{
	if (set == 0 || set > SCAN_SETS)
		return 0;
	int len = codeplug_kv_get_at(KEY(set), SCAN_SET_NAME_LEN, h, (uint16_t)(4u * max));
	uint32_t n = len > 0 ? (uint32_t)len / 4u : 0;
	n = n > max ? max : n;
	for (uint32_t i = 0; i < n; i++)
		h[i] = rd((const uint8_t *)&h[i]);
	return (uint8_t)n;
}

void scan_set_name(uint8_t set, char out[SCAN_SET_NAME_LEN + 1u])
{
	memset(out, 0, SCAN_SET_NAME_LEN + 1u);
	if (set != 0 && set <= SCAN_SETS)
		(void)codeplug_kv_get_at(KEY(set), 0, out, SCAN_SET_NAME_LEN);
}

bool scan_set_there(uint8_t set)
{
	return set != 0 && set <= SCAN_SETS && codeplug_kv_get(KEY(set), NULL, 0) > 0;
}

bool scan_set_full(uint8_t set)
{
	return set != 0 && set <= SCAN_SETS && codeplug_kv_get(KEY(set), NULL, 0) >= (int)BYTES;
}

bool scan_set_has(uint8_t set, uint32_t zone)
{
	uint8_t b[32];
	if (set == 0 || set > SCAN_SETS)
		return false;
	for (uint16_t at = SCAN_SET_NAME_LEN; at < BYTES; at = (uint16_t)(at + sizeof b)) {
		int left = codeplug_kv_get_at(KEY(set), at, b, sizeof b);
		for (int i = 0; i + 4 <= (int)sizeof b && i + 4 <= left; i += 4) {
			if (rd(&b[i]) == zone)
				return true;
		}
		if (left <= (int)sizeof b)
			break;
	}
	return false;
}

// Set's value: its length, the name at least
static uint16_t load(uint8_t set, uint8_t work[BYTES])
{
	memset(work, 0, SCAN_SET_NAME_LEN);
	int len = codeplug_kv_get(KEY(set), work, BYTES);
	len = len > (int)BYTES ? (int)BYTES : len;
	return len < (int)SCAN_SET_NAME_LEN ? SCAN_SET_NAME_LEN : (uint16_t)(len - (len - (int)SCAN_SET_NAME_LEN) % 4);
}

bool scan_set_put(uint8_t set, uint32_t zone, bool in)
{
	if (set == 0 || set > SCAN_SETS)
		return false;
	uint8_t work[BYTES];
	uint16_t len = load(set, work), at = SCAN_SET_NAME_LEN;
	while (at < len && rd(&work[at]) != zone)
		at = (uint16_t)(at + 4u);
	if (in == (at < len))
		return true;
	if (in) {
		if (len + 4u > BYTES)
			return false;
		wr(&work[len], zone);
		len = (uint16_t)(len + 4u);
	} else {
		memmove(&work[at], &work[at + 4u], (size_t)(len - at - 4u));
		len = (uint16_t)(len - 4u);
	}
	return len == SCAN_SET_NAME_LEN && work[0] == '\0' ? codeplug_kv_remove(KEY(set)) : codeplug_kv_set(KEY(set), work, len);
}

void scan_sets_renamed(uint32_t was, uint32_t now)
{
	for (uint8_t s = 1; s <= SCAN_SETS && was != now; s++) {
		uint8_t work[BYTES];
		uint16_t len = load(s, work);
		for (uint16_t at = SCAN_SET_NAME_LEN; at < len; at = (uint16_t)(at + 4u)) {
			if (rd(&work[at]) == was) {
				wr(&work[at], now);
				(void)codeplug_kv_set(KEY(s), work, len);
				break;
			}
		}
	}
}
#endif
