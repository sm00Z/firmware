// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 The sm00Z Authors (receive only)
// YSF channels in the codeplug (docs/spec/ysf-codeplug.md): the parameter block of a channel of kind 6. Bytes in, values
// out. Built with CONFIG_YSF
#ifndef RFOUNDRY_YSF_CODEPLUG_H
#define RFOUNDRY_YSF_CODEPLUG_H

#include <stdbool.h>
#include <stdint.h>
#include "codeplug/codeplug.h"

#define YSF_CP_DGID_MAX		99u
#define YSF_CP_CHAN_LEN		3u
#define YSF_CP_FLAG_VW		0x01u	// transmit VW: kept, not used
typedef struct {
	uint8_t tx_dgid;	// 0..99: kept, not used
	uint8_t rx_dgid;	// 0..99; 0 hears every DG-ID
	bool tx_vw;		// kept, not used (both voices are received)
} ysf_chan_t;

// Decode len bytes of a block (a short one, or none, takes the defaults: 0, 0 and DN); a value out of range reads as 0
void ysf_chan_decode(const uint8_t *b, int len, ysf_chan_t *out);
void ysf_chan_encode(const ysf_chan_t *c, uint8_t out[YSF_CP_CHAN_LEN]);
// Channel number's block from its tag (ch read by codeplug_channel); false when it isn't a live YSF channel
bool ysf_chan_load(uint16_t number, const channel_t *ch, ysf_chan_t *out);
// Write ch at number as a YSF channel (channel-modes.md 2.4): the base record as the safe stand-in, then the tag with c's
// block; a channel that is YSF already keeps the rest of its tag
bool ysf_chan_save(uint16_t number, const channel_t *ch, const ysf_chan_t *c);

#endif
