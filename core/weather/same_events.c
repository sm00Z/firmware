// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
#include "weather/same_events.h"

#include <stddef.h>

const same_event_t same_events[] = {
	{ "ADR", SAME_ADVISORY },
	{ "AVA", SAME_WATCH },
	{ "AVW", SAME_WARNING },
	{ "BLU", SAME_WARNING },
	{ "BZW", SAME_WARNING },
	{ "CAE", SAME_WARNING },
	{ "CDW", SAME_WARNING },
	{ "CEM", SAME_WARNING },
	{ "CFA", SAME_WATCH },
	{ "CFW", SAME_WARNING },
	{ "DMO", SAME_TEST },
	{ "DSW", SAME_WARNING },
	{ "EAN", SAME_WARNING },
	{ "EQW", SAME_WARNING },
	{ "EVI", SAME_WARNING },
	{ "EWW", SAME_WARNING },
	{ "FFA", SAME_WATCH },
	{ "FFS", SAME_ADVISORY },
	{ "FFW", SAME_WARNING },
	{ "FLA", SAME_WATCH },
	{ "FLS", SAME_ADVISORY },
	{ "FLW", SAME_WARNING },
	{ "FRW", SAME_WARNING },
	{ "HLS", SAME_ADVISORY },
	{ "HMW", SAME_WARNING },
	{ "HUA", SAME_WATCH },
	{ "HUW", SAME_WARNING },
	{ "HWA", SAME_WATCH },
	{ "HWW", SAME_WARNING },
	{ "LAE", SAME_WARNING },
	{ "LEW", SAME_WARNING },
	{ "MEP", SAME_WARNING },
	{ "NIC", SAME_ADVISORY },
	{ "NMN", SAME_ADVISORY },
	{ "NPT", SAME_TEST },
	{ "NUW", SAME_WARNING },
	{ "RHW", SAME_WARNING },
	{ "RMT", SAME_TEST },
	{ "RWT", SAME_TEST },
	{ "SMW", SAME_WARNING },
	{ "SPS", SAME_ADVISORY },
	{ "SPW", SAME_WARNING },
	{ "SQW", SAME_WARNING },
	{ "SSA", SAME_WATCH },
	{ "SSW", SAME_WARNING },
	{ "SVA", SAME_WATCH },
	{ "SVR", SAME_WARNING },
	{ "SVS", SAME_ADVISORY },
	{ "TOA", SAME_WATCH },
	{ "TOE", SAME_WARNING },
	{ "TOR", SAME_WARNING },
	{ "TRA", SAME_WATCH },
	{ "TRW", SAME_WARNING },
	{ "TSA", SAME_WATCH },
	{ "TSW", SAME_WARNING },
	{ "VOW", SAME_WARNING },
	{ "WSA", SAME_WATCH },
	{ "WSW", SAME_WARNING },
};
const uint8_t same_event_count = sizeof same_events / sizeof same_events[0];

const same_event_t *same_event(const char *code)
{
	for (unsigned k = 0; k < same_event_count; k++) {
		const char *c = same_events[k].code;
		if (c[0] == code[0] && c[1] == code[1] && c[2] == code[2])
			return &same_events[k];
	}
	return NULL;
}

same_urgency_t same_urgency(const char *code)
{
	const same_event_t *e = same_event(code);
	if (e)
		return (same_urgency_t)e->urgency;
	switch (code[2]) {
	case 'W':
	case 'E':
		return SAME_WARNING;
	case 'A':
		return SAME_WATCH;
	case 'S':
		return SAME_ADVISORY;
	case 'T':
		return SAME_TEST;
	default:
		return SAME_UNKNOWN;
	}
}
