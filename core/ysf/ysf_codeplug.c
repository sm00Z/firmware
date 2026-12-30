// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 The sm00Z Authors (receive only)
// YSF channels in the codeplug (ysf_codeplug.h, docs/spec/ysf-codeplug.md)
#include <string.h>
#include "config.h"
#include "ysf/ysf_codeplug.h"
#include "codeplug/codeplug_tag.h"

#if CONFIG_YSF

void ysf_chan_decode(const uint8_t *b, int len, ysf_chan_t *out)
{
	uint8_t tx = len >= 1 ? b[0] : 0u, rx = len >= 2 ? b[1] : 0u;

	out->tx_dgid = tx <= YSF_CP_DGID_MAX ? tx : 0u;
	out->rx_dgid = rx <= YSF_CP_DGID_MAX ? rx : 0u;
	out->tx_vw = len >= 3 && (b[2] & YSF_CP_FLAG_VW) != 0;
}

void ysf_chan_encode(const ysf_chan_t *c, uint8_t out[YSF_CP_CHAN_LEN])
{
	out[0] = c->tx_dgid <= YSF_CP_DGID_MAX ? c->tx_dgid : 0u;
	out[1] = c->rx_dgid <= YSF_CP_DGID_MAX ? c->rx_dgid : 0u;
	out[2] = c->tx_vw ? YSF_CP_FLAG_VW : 0u;
}

bool ysf_chan_load(uint16_t number, const channel_t *ch, ysf_chan_t *out)
{
	uint8_t b[YSF_CP_CHAN_LEN + 8u + CODEPLUG_TAG_HEAD_MAX];
	const int cap = (int)(sizeof b - CODEPLUG_TAG_HEAD_MAX);
	int len;

	if (ch->kind != CODEPLUG_KIND_YSF)
		return false;
	len = codeplug_tag_params(number, ch, b, (uint16_t)cap);
	if (len < 0)
		return false;
	ysf_chan_decode(b, len < cap ? len : cap, out);
	return true;
}

bool ysf_chan_save(uint16_t number, const channel_t *ch, const ysf_chan_t *yc)
{
	channel_t c = *ch;
	uint8_t blk[YSF_CP_CHAN_LEN];
	codeplug_tag_t t = { .kind = CODEPLUG_KIND_YSF, .system = CODEPLUG_SYSTEM_NONE,
			     .flags = ch->rx_only ? 0u : CODEPLUG_TAG_TX };

	// The safe stand-in: DMR, receive only (the tag carries transmit allowed)
	c.kind = CODEPLUG_KIND_YSF;
	c.system = CODEPLUG_SYSTEM_NONE;
	c.mode = RADIO_MODE_DMR;
	c.rx_only = true;
	ysf_chan_encode(yc, blk);
	return codeplug_set_channel(number, &c) && (codeplug_tag_rewrite(number, c.name, &t, blk, sizeof blk) ||
						     codeplug_tag_write(number, c.name, &t, blk, sizeof blk));
}

#endif	// CONFIG_YSF
