// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// codeplug_kv.h's record families for a test with its own settings area: no store, so the ranges below 0x4000, over the
// test's codeplug_kv_begin and _next
#ifndef RFOUNDRY_KV_RECORDS_H
#define RFOUNDRY_KV_RECORDS_H

#include "codeplug/codeplug_kv.h"

uint16_t codeplug_kv_records(codeplug_rec_t f)
{
	return f == CODEPLUG_REC_TAG ? 0x400u : f == CODEPLUG_REC_ENTRY ? 0x100u : 16u;
}

uint16_t codeplug_kv_record(codeplug_rec_t f, uint16_t n)
{
	uint16_t base = f == CODEPLUG_REC_TAG ? CODEPLUG_KEY_CH_TAG : f == CODEPLUG_REC_ENTRY ? CODEPLUG_KEY_SYS_CHAN : CODEPLUG_KEY_W2_SCANLIST;
	return n < codeplug_kv_records(f) ? (uint16_t)(base + n) : CODEPLUG_KV_NONE;
}

void codeplug_kv_system_begin(codeplug_kv_system_t *w, uint8_t system)
{
	w->at = -1;
	w->system = system;
	w->store = false;
	codeplug_kv_begin(&w->c, CODEPLUG_KEY_SYS_CHAN, (uint16_t)(CODEPLUG_KEY_SYS_CHAN + 0xFFu));
}

int codeplug_kv_system_next(codeplug_kv_system_t *w, uint16_t *n, void *buf, uint16_t max)
{
	uint16_t key;
	int len;
	while ((len = codeplug_kv_next(&w->c, &key, buf, max)) >= 0) {
		if (len >= 1 && *(const uint8_t *)buf == w->system) {
			*n = (uint16_t)(key - CODEPLUG_KEY_SYS_CHAN);
			break;
		}
	}
	return len;
}

#endif
