// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// A made-up P25 Phase 1 trunked site as symbols: a control channel and two voice channels, as the firmware's own encoders make them.
//
//   site PREFIX SEED SECONDS SCENARIO [first call at, s]     writes PREFIX.0.sym (control), .1.sym, .2.sym and PREFIX.calls
//
// SCENARIO 0 calls of 2 to 6 s, 1 short calls of 0.7 to 2 s, 2 conversations (replies on the same channel), 3 overlapping calls,
//          4 a call elsewhere right after each one
// From the environment: LEAD the voice starts this many ms after its announcement; PRE what the channel sends until then (0 nothing,
// 1 plain terminators, 2 and 3 ones with link control); MBT=1 announcements in packets with both channels, 2 in both forms;
// IDEN0=1 the site names channel identifier 0 too; LARGE=1 a large system's neighbors; TGS the talk groups; WACN SYS RFSS SITE NAC CC the site's identity. The defaults are the example codeplug's Cedar site.
// Every announcement goes to stderr. The calls' list: start, end, talk group, radio, voice channel.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "p25/p25.h"
#include "p25/p25_tsbk.h"
#include "air/air_syms.h"
static int ev(const char *k, int d)
{
	char *p = getenv(k);
	return p ? strtol(p, 0, 0) : d;
}
#define NAC ev("NAC", 0x123)
static unsigned long long st;
static unsigned rn(unsigned n)
{
	st ^= st << 13;
	st ^= st >> 7;
	st ^= st << 17;
	return (unsigned)((st >> 20) % n);
}
static unsigned char *ch[3];
static long N;
static long put(int c, long at, const uint8_t *u, int ns)
{
	for (int i = 0; i < ns && at + i < N; i++)
		ch[c][at + i] = air_sym_get(u, i);
	return at + ns;
}
typedef struct {
	long t0, te, hang;
	int tg, src, c;
	int grant;
	long next;
} call_t;
static call_t cl[4000];
static int nc;
static void frame(uint8_t im[11])
{
	static int k;
	k++;
	for (int i = 0; i < 11; i++)
		im[i] = (uint8_t)rn(256);
	im[0] = (uint8_t)(0x50 + (k / 9 % 32));
	im[1] = (uint8_t)(0xF0);
}
static void voice(const call_t *k, int grantless)
{
	static uint8_t u[P25_UNIT_BYTES_MAX];
	long at = k->t0;
	uint8_t lc[P25_LC_BYTES], es[P25_ES_BYTES] = {0}, h[P25_HDR_BYTES] = {0};
	es[9] = 0x80;
	h[9] = 0;
	p25_lc_t l = {.lcf = P25_LCF_GROUP, .tgid = k->tg, .src = k->src};
	p25_lc_build(&l, lc);
	h[10] = 0x80;
	h[11] = 0;
	h[12] = 0;
	h[13] = k->tg >> 8;
	h[14] = k->tg;
	int n;
	int pre = ev("PRE", 0);
	if (pre) {
		long p = k->t0 - ev("LEAD", 125) * 48 / 10 + 200;
		while (1) {
			int d = pre == 1 ? P25_DUID_TDU : P25_DUID_TDULC;
			n = pre == 1 ? p25_unit_syms(P25_DUID_TDU) : P25_TDULC_SYMS;
			if (p + n > at) {
				for (; p < at; p++)
					ch[k->c][p] = (p & 1) ? 1 : 3;
				break;
			}
			memset(u, 0, sizeof u);
			p25_unit_begin(u, n, NAC, d, P25_SS_IDLE);
			if (pre != 1) {
				p25_lc_t o = l;
				if (pre == 2)
					o.tgid = 999, o.src = 77;
				if (pre == 3)
					o.tgid = 0, o.src = 0;
				uint8_t r[P25_LC_BYTES];
				p25_lc_build(&o, r);
				p25_tdulc_put(u, r);
			}
			p = put(k->c, p, u, n);
		}
	}
	memset(u, 0, sizeof u);
	n = p25_unit_syms(P25_DUID_HDU);
	p25_unit_begin(u, n, NAC, P25_DUID_HDU, P25_SS_IDLE);
	p25_hdu_put(u, h);
	at = put(k->c, at, u, n);
	for (int i = 0; at < k->te; i++) {
		memset(u, 0, sizeof u);
		int d = i & 1 ? P25_DUID_LDU2 : P25_DUID_LDU1;
		n = P25_LDU_SYMS;
		p25_unit_begin(u, n, NAC, d, P25_SS_IDLE);
		if (i & 1)
			p25_ldu_es_put(u, es);
		else
			p25_ldu_lc_put(u, lc);
		uint8_t ls[2] = {0, 0};
		p25_ldu_lsd_put(u, ls);
		for (int f = 0; f < 9; f++) {
			uint8_t im[11];
			frame(im);
			p25_ldu_voice_put(u, f, im);
		}
		at = put(k->c, at, u, n);
	}
	long he = at + k->hang;
	do {
		memset(u, 0, sizeof u);
		n = P25_TDULC_SYMS;
		p25_unit_begin(u, n, NAC, P25_DUID_TDULC, P25_SS_IDLE);
		p25_tdulc_put(u, lc);
		at = put(k->c, at, u, n);
	} while (at < he);
	(void)grantless;
}
#define ID(f) (0x1000 | ((f) - 150000000) / 2500)
static unsigned pcrc(const uint8_t *d, int n)
{
	unsigned c = 0;
	for (int i = 0; i < n; i++)
		for (int b = 7; b >= 0; b--) {
			unsigned x = (c >> 31) ^ (d[i] >> b & 1);
			c = c << 1 ^ (x ? 0x04C11DB7u : 0);
		}
	return ~c;
}
int main(int a, char **v)
{
	if (a < 5)
		return 2;
	int mbt = ev("MBT", 0);
	long LEAD = ev("LEAD", 125) * 48 / 10;
	st = atoi(v[2]) * 7777777ull + 99;
	double secs = atof(v[3]);
	int sc = atoi(v[4]);
	N = (long)(secs * 4800);
	for (int i = 0; i < 3; i++) {
		ch[i] = malloc(N);
		memset(ch[i], 4, N);
	}
	const int vf[3] = {0, 151700000, 151850000};
	int tgs[] = {1001, 1011, 1021, 201, 1002, 1003, 1012, 1022, 1031, 1041};
	if (getenv("TGS")) {
		char *p = strdup(getenv("TGS"));
		int i = 0;
		for (p = strtok(p, ","); p && i < 10; p = strtok(0, ","))
			tgs[i++] = atoi(p);
	}
	long t = 4800 * (a > 5 ? atoi(v[5]) : 12);
	while (t < N - 4800 * 9) {
		int len = sc == 1 ? 3360 + rn(6240) : 9600 + rn(19200);
		int c = 1 + rn(2), tg = tgs[rn(10)], reps = sc == 2 ? 1 + rn(5) : 1;
		for (int r = 0; r < reps; r++) {
			cl[nc] = (call_t){.t0 = t + rn(480) + 240,
			                  .te = t + len,
			                  .hang = sc == 4   ? 3000 + rn(16000)
			                          : sc == 2 ? 600 + rn(9000)
			                                    : 600 + rn(2400),
			                  .tg = tg,
			                  .src = 100001 + rn(500),
			                  .c = c,
			                  .grant = ev("MBT", 1)};
			t = cl[nc].te + cl[nc].hang + 900;
			nc++;
			len = 3360 + rn(9600);
		}
		if (sc == 4) {
			int o = 3 - c, g;
			do
				g = tgs[rn(10)];
			while (g == tg);
			cl[nc] = (call_t){.t0 = cl[nc - 1].te + 960 + rn(13440),
			                  .hang = 1000,
			                  .tg = g,
			                  .src = 100777,
			                  .c = o,
			                  .grant = ev("MBT", 1)};
			cl[nc].te = cl[nc].t0 + 3840 + rn(10560);
			if (cl[nc].te + 5000 > t)
				t = cl[nc].te + 5000;
			nc++;
		}
		if (sc == 3) {
			int o = 3 - c;
			cl[nc] = (call_t){.t0 = cl[nc - 1].t0 + rn(9600),
			                  .te = 0,
			                  .hang = 1000,
			                  .tg = tgs[rn(10)],
			                  .src = 100777,
			                  .c = o,
			                  .grant = ev("MBT", 1)};
			cl[nc].te = cl[nc].t0 + 4800 + rn(14400);
			if (cl[nc].te + 5000 > t)
				t = cl[nc].te + 5000;
			nc++;
		}
		t += 4800 * (1 + rn(sc == 3 ? 2 : 5));
		if (a > 6 && nc == 3)
			t += 4800 * atoi(v[6]);
	}
	for (int i = 0; i < nc; i++)
		voice(&cl[i], 0);
	static uint8_t u[P25_UNIT_BYTES_MAX];
	int seq = 0;
	for (long at = 0; at < N;) {
		uint8_t b[3][12];
		int n = 0;
		static int wn, wa;
		static double wq;
		if (ev("LARGE", 0)) {
			wq += 0.75;
			if (wq >= 1 && !0) {
				int busy = 0;
				for (int i = 0; i < nc; i++)
					if (at >= cl[i].t0 - LEAD && at < cl[i].t0 - LEAD + 400)
						busy = 1;
				if (!busy) {
					wq -= 1;
					p25_tsbk_t m = {0};
					int w = wn++ % 4;
					if (w == 0) {
						m.kind = P25_TSBK_NET;
						m.opcode = 0x3B;
						m.u.net.wacn = ev("WACN", 0x12345);
						m.u.net.sysid = ev("SYS", 0x123);
						m.u.net.ch = ID(ev("CC", 151002500));
					} else if (w == 1) {
						m.kind = P25_TSBK_RFSS;
						m.opcode = 0x3A;
						m.u.site.sysid = ev("SYS", 0x123);
						m.u.site.rfss = ev("RFSS", 1);
						m.u.site.site = ev("SITE", 1);
						m.u.site.ch = ID(ev("CC", 151002500));
					} else {
						static const int nb[5] = {151242500, 151137500, 152007500, 151317500,
						                          152262500};
						int q = wa++ % 5;
						m.kind = P25_TSBK_ADJ;
						m.opcode = 0x3C;
						m.u.site.sysid = ev("SYS", 0x123);
						m.u.site.rfss = 1;
						m.u.site.site = 40 + q;
						m.u.site.flags = 7;
						m.u.site.ch = ID(nb[q]);
					}
					p25_mbt_status_make(&m, b[0], b[1]);
					memset(u, 0, sizeof u);
					int ns = p25_blocks_syms(2);
					p25_unit_begin(u, ns, NAC, P25_DUID_PDU, P25_SS_IDLE);
					p25_block_put(u, 0, b[0]);
					p25_block_put(u, 1, b[1]);
					at = put(0, at, u, ns);
					continue;
				}
			}
		}
		if (mbt) {
			int did = 0;
			for (int i = 0; i < nc; i++) {
				long g0 = cl[i].t0 - LEAD;
				if (at >= g0 && cl[i].grant > 0 && at < cl[i].te + ev("TAIL", 0) * 48 / 10 &&
				    at >= cl[i].next) {
					cl[i].next = at + ev("GAP", 0) * 48 / 10;
					p25_mbt_t h = {.format = 0x17, .sap = 61, .mfid = 0, .blocks = 1, .opcode = 0};
					uint8_t d[12] = {0};
					p25_mbt_make(&h, b[0]);
					b[0][3] = cl[i].src >> 16;
					b[0][4] = cl[i].src >> 8;
					b[0][5] = cl[i].src;
					p25_tsbk_seal(b[0]);
					int c = ID(vf[cl[i].c]);
					int up = c + 200;	// the radios' channel: another number, nothing to hear there
					d[2] = c >> 8;		// (0 and 1: reserved)
					d[3] = c;
					d[4] = up >> 8;
					d[5] = up;
					d[6] = cl[i].tg >> 8;
					d[7] = cl[i].tg;
					unsigned q = pcrc(d, 8);
					d[8] = q >> 24;
					d[9] = q >> 16;
					d[10] = q >> 8;
					d[11] = q;
					memset(u, 0, sizeof u);
					int ns = p25_blocks_syms(2);
					p25_unit_begin(u, ns, NAC, P25_DUID_PDU, P25_SS_IDLE);
					p25_block_put(u, 0, b[0]);
					p25_block_put(u, 1, d);
					at = put(0, at, u, ns);
					fprintf(stderr, "%.3f M %d %d %d\n", at / 4800., cl[i].tg, cl[i].src, cl[i].c);
					cl[i].grant--;
					did = 1;
					break;
				}
			}
			if (did)
				continue;
		}
		static int un;
		un++;
		for (int i = 0; i < nc && n < 2; i++) {
			long g0 = cl[i].t0 - LEAD,
			     ge = ev("GREP", 0) ? cl[i].te + ev("TAIL", 0) * 48 / 10 : cl[i].te + cl[i].hang / 2;
			if (at >= g0 && at < ge) {
				p25_tsbk_t m = {.kind = P25_TSBK_GRANT,
				                .opcode = mbt != 1 && (ev("GREP", 0) || at < g0 + 800) ? P25_OP_GRP_V_GRANT
				                                                                   : P25_OP_GRP_V_UPDT};
				if (m.opcode == P25_OP_GRP_V_UPDT && (un % 3))
					continue;
				m.u.grant.ch = ID(vf[cl[i].c]);
				m.u.grant.tg = cl[i].tg;
				m.u.grant.src = cl[i].src;
				m.u.grant.has_svc = m.opcode == P25_OP_GRP_V_GRANT;
				fprintf(stderr, "%.3f %s %d %d %d\n", at / 4800.,
				        m.opcode == P25_OP_GRP_V_GRANT ? "G" : "U", cl[i].tg, cl[i].src, cl[i].c);
				p25_tsbk_make(&m, b[n++]);
			}
		}
		if (ev("LARGE", 0) && n < 3) {
			memset(b[n], 0, 12);
			b[n][0] = seq & 1 ? 0x09 : 0x05;
			b[n][1] = 0x90;
			b[n][2] = 0x12;
			n++;
		}
		while (n < 3) {
			p25_tsbk_t m = {0};
			switch (seq++ % 4) {
			case 0:
				m.kind = P25_TSBK_NET;
				m.u.net.wacn = ev("WACN", 0x12345);
				m.u.net.sysid = ev("SYS", 0x123);
				m.u.net.ch = ID(ev("CC", 151002500));
				break;
			case 1:
				m.kind = P25_TSBK_RFSS;
				m.u.site.sysid = ev("SYS", 0x123);
				m.u.site.rfss = ev("RFSS", 1);
				m.u.site.site = ev("SITE", 1);
				m.u.site.ch = ID(ev("CC", 151002500));
				break;
			case 2:
				m.kind = P25_TSBK_IDEN;
				static int idens;
				m.u.iden.id = ev("IDEN0", 0) && (idens++ & 1) ? 0 : 1;
				m.u.iden.form = P25_OP_IDEN_UP_VU;
				m.u.iden.base = 150000000 / 5;
				m.u.iden.spacing = 20;
				m.u.iden.bw_khz8 = 100;
				break;
			default:
				m.kind = P25_TSBK_SYS_SRV;
				m.u.svc.avail = m.u.svc.supp = 0x1F;
			}
			p25_tsbk_make(&m, b[n++]);
		}
		for (int k = 0; k < 3; k++) {
			b[k][0] = (b[k][0] & 0x7f) | (k == 2 ? 0x80 : 0);
			p25_tsbk_seal(b[k]);
		}
		memset(u, 0, sizeof u);
		int ns = p25_blocks_syms(3);
		p25_unit_begin(u, ns, NAC, P25_DUID_TSDU, P25_SS_IDLE);
		for (int k = 0; k < 3; k++)
			p25_block_put(u, k, b[k]);
		at = put(0, at, u, ns);
	}
	char fn[200];
	for (int i = 0; i < 3; i++) {
		sprintf(fn, "%s.%d.sym", v[1], i);
		FILE *f = fopen(fn, "wb");
		fwrite(ch[i], 1, N, f);
		fclose(f);
	}
	sprintf(fn, "%s.calls", v[1]);
	FILE *f = fopen(fn, "w");
	for (int i = 0; i < nc; i++)
		fprintf(f, "%.3f %.3f %d %d %d\n", cl[i].t0 / 4800., cl[i].te / 4800., cl[i].tg, cl[i].src, cl[i].c);
	fclose(f);
	return 0;
}
