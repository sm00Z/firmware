// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// A channel's default talk target (codeplug.h, docs/spec/dmr-voice.md 2). Only codeplug_contact() and
// codeplug_listen_list() underneath, so the host tests' codeplug fakes serve it too
#include "config.h"
#include "codeplug/codeplug.h"
#include <string.h>

#if CONFIG_DMR

uint16_t codeplug_channel_talk_contact(const channel_t *ch)
{
	if (ch->contact != 0) {
		return ch->contact;
	}
	// No TX contact: the first talkgroup of the RX group list. qdmr's open-firmware encoder writes a channel's TX
	// contact or its group list, never both
	codeplug_list_walk_t w;
	contact_t c;
	uint16_t n;
	codeplug_list_begin(&w, ch->listen_list);
	while ((n = codeplug_list_next(&w)) != 0) {
		if (codeplug_contact(n, &c) && c.type != CONTACT_PRIVATE) {
			return n;
		}
	}
	return 0;
}

#endif

#if CONFIG_DMR
// Scanner fork (codeplug.h): the continuation of the list called name
uint16_t codeplug_listen_more(char name[CODEPLUG_NAME_LEN + 1])
{
	char have[CODEPLUG_NAME_LEN + 1];
	size_t n = strlen(name);

	if (n == 0)
		return 0;
	if (n > CODEPLUG_NAME_LEN - 1u)
		n = CODEPLUG_NAME_LEN - 1u;
	name[n] = '+';
	name[n + 1] = '\0';
	for (uint16_t i = 1; i <= codeplug_lists_max(); i++)
		if (codeplug_list_name(i, have) && strcmp(have, name) == 0)
			return i;
	return 0;
}
#endif
