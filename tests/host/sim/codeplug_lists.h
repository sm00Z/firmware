// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// For a test with its own codeplug: the limits, and the readers that go through a list or an ID's contacts, over the
// test's codeplug_listen_list and codeplug_contacts_each
#ifndef RFOUNDRY_CODEPLUG_LISTS_H
#define RFOUNDRY_CODEPLUG_LISTS_H

#include <string.h>
#include "codeplug/codeplug.h"

uint16_t codeplug_channels_max(void) { return CODEPLUG_CHANNELS_MAX; }
uint16_t codeplug_zones_max(void) { return CODEPLUG_ZONES_MAX; }
#if CONFIG_DMR
uint16_t codeplug_contacts_max(void) { return CODEPLUG_CONTACTS_MAX; }
uint16_t codeplug_lists_max(void) { return CODEPLUG_LISTS_MAX; }

bool codeplug_list_name(uint16_t index, char out[CODEPLUG_NAME_LEN + 1])
{
	static listen_list_t l;
	bool ok = index != 0 && codeplug_listen_list(index, &l);
	if (ok) {
		memcpy(out, l.name, CODEPLUG_NAME_LEN + 1);
	}
	return ok;
}

void codeplug_list_begin(codeplug_list_walk_t *w, uint16_t index)
{
	w->index = index;
	w->at = 0;
}

uint16_t codeplug_list_next(codeplug_list_walk_t *w)
{
	static listen_list_t l;
	return w->index != 0 && codeplug_listen_list(w->index, &l) && w->at < l.count ? l.contacts[w->at++] : 0;
}

typedef struct {
	uint32_t id;
	bool group;
	uint8_t n, max;
	uint16_t *index;
} lists_same_t;

static bool lists_same(uint16_t index, const contact_t *c, void *ctx)
{
	lists_same_t *s = ctx;
	if (c != NULL && c->id == s->id && (c->type != CONTACT_PRIVATE) == s->group) {
		s->index[s->n++] = index;
	}
	return s->n < s->max;
}

uint8_t codeplug_contacts_same(uint32_t id, bool group, uint16_t *index, uint8_t max)
{
	lists_same_t s = { .id = id, .group = group, .max = max, .index = index };
	codeplug_contacts_each(lists_same, &s);
	return s.n;
}
#endif

#endif
