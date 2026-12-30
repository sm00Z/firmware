// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// System Fusion calls on one channel as symbols, for signal.c (PULSE=ysf): made with the frame builder of the firmware's host tests.
//
//   fusion PREFIX SEED SECONDS [dn|vw|both [DG-ID, -1 random]]     writes PREFIX.sym and PREFIX.calls (start, end, vw, DG-ID)
//
// A VW call's voice is random full rate frames, loud enough to be told from silence; a DN call's is silence.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ysf/ysf.h"
#include "ysf/ysf_engine.h"
#include "air/air_syms.h"

static unsigned long long st;
static unsigned rn(unsigned n)
{
	st ^= st << 13;
	st ^= st >> 7;
	st ^= st << 17;
	return (unsigned)((st >> 20) % n);
}

static long call(unsigned char *ch, long at, long end, bool vw, int dgid, int frames)
{
	static ysf_call_tx_t tx;
	ysf_tx_id_t id = { .callsign = "N0CALL", .radio_id = "K7Q2Z", .dgid = (uint8_t)dgid, .vw = vw };
	int voices = 0;

	ysf_call_tx_begin(&tx, &id);
	while (!ysf_call_tx_done(&tx)) {
		uint16_t first, n = ysf_call_tx_ready(&tx, &first);
		if (n) {
			for (int i = 0; i < n && at < end; i++)
				ch[at++] = air_sym_get(ysf_call_tx_syms(&tx), (uint16_t)(first + i));
			ysf_call_tx_sent(&tx, n);
			continue;
		}
		uint8_t v[YSF_VW_BYTES] = { 0 };
		if (vw) {
			for (int i = 0; i < 11; i++)
				v[i] = (uint8_t)rn(256);
			v[0] = (uint8_t)(0x50 + voices / 9 % 32);
			v[1] = 0xF0;
		}
		if (voices++ < frames * 5)
			ysf_call_tx_voice(&tx, v);
		else
			ysf_call_tx_end(&tx, v);
	}
	return at;
}

int main(int c, char **v)
{
	if (c < 4)
		return 2;
	st = (unsigned long long)atoi(v[2]) * 7919 + 88172645463325252ull;
	const long n = atol(v[3]) * 4800;
	const char *kind = c > 4 ? v[4] : "both";
	const int only = c > 5 ? atoi(v[5]) : -1;
	unsigned char *ch = malloc((size_t)n);
	char name[300];
	memset(ch, 4, (size_t)n);
	snprintf(name, sizeof name, "%s.calls", v[1]);
	FILE *f = fopen(name, "w");
	for (long at = 12 * 4800 + (long)rn(4800); at < n;) {
		bool vw = !strcmp(kind, "vw") || (!strcmp(kind, "both") && rn(2));
		int dgid = only >= 0 ? only : (int)rn(100);
		long to = call(ch, at, n, vw, dgid, 10 + (int)rn(50));
		fprintf(f, "%.3f %.3f %d %d\n", at / 4800., to / 4800., vw, dgid);
		at = to + 2400 + (long)rn(12000);
	}
	fclose(f);
	snprintf(name, sizeof name, "%s.sym", v[1]);
	f = fopen(name, "wb");
	fwrite(ch, 1, (size_t)n, f);
	fclose(f);
	return 0;
}
