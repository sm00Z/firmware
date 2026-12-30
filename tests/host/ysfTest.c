// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 The sm00Z Authors (receive only: the engine is fed by a made-up sender)
// YSF (core/ysf): the frame's channels against reference frames from another implementation of the
// format, the FEC under bit errors and soft values, a made-up sender through the framer into the call layer, and the engine on
// a made-up provider: a call heard with its callsigns and voice in order, late entry, the DG-ID squelch, a lost signal.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ysf/ysf_engine.h"
#include "dmr/ambe/ambeFec.h"
#include "air/air_syms.h"
#include "fec/crc16.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint32_t rng_state = 0x5EED1234;
static uint32_t rng(void)
{
	rng_state ^= rng_state << 13;
	rng_state ^= rng_state >> 17;
	rng_state ^= rng_state << 5;
	return rng_state;
}

static void hex(const char *s, uint8_t *out, size_t n)
{
	for (size_t i = 0; i < n; i++) {
		unsigned v;

		sscanf(s + 2 * i, "%2x", &v);
		out[i] = (uint8_t)v;
	}
}

// ── Reference frames ──
// A communications frame's FICH (FI 1, CS 2, FN 3, FT 6, DT 2) and one with every field away from zero
static const char *fich_ref[2] = {
	"102D40AD99FEB2F3933D842011ECD20443F16F33CB1F81CD2C",
	"31D082B423FFB6082E3A839FA3C8203A57B57D393070B0EFF7",
};
static const ysf_fich_t fich_in[2] = {
	{ .fi = 1, .cs = 2, .fn = 3, .ft = 6, .dt = 2 },
	{ .fi = 1, .cs = 2, .cm = 3, .bn = 1, .bt = 2, .fn = 7, .ft = 7, .dev = true, .mr = 2, .voip = true, .dt = 3,
	  .sql = true, .dgid = 99 },
};
// A header's payload: CSD1 "ALL       SP9ABC    ", CSD2 all spaces
static const char *head_ref =
	"F7235C101FA07F3EC0DF2363C017607F1C88B7185A82969A1C149DB9A85ABA46921014BEA9A00B7FBE451C8EC675A8F77FB81110F2"
	"C613730070250C4992B83DEF0E84251E4994641373063ABBD58AD18B1373F60DFBD5890193";
// A DN payload: DCH "SP9ABC    " and five voice frames' 49 bits
static const char *dn_ref =
	"F73C376E944CCD265663B16BB0B50C6EA4778A23B606B7A2239CF9B7B3D003C0C5F66A890F8C7574875998374758097B93C1D5F72F"
	"55FFB917E0493FDC356114C53EC7D04C541FC95BD101D93B0CC5FB8A9C08E21B49592279BF";
static const char *dn_bits =
	"1011010101011010010010011010110001111001101111001010111101000100010111111111001011111011001100100010100110"
	"0001100001000011110100111001000000000001110110100110001000001001101010011100101101111011101100100011101001"
	"110000111010001010001100000011111";

static void testReference(void)
{
	static const uint8_t pn[20] = { 0x93, 0xD7, 0x51, 0x21, 0x9C, 0x2F, 0x6C, 0xD0, 0xEF, 0x0F,
					0xF8, 0x3D, 0xF1, 0x73, 0x20, 0x94, 0xED, 0x1E, 0x7C, 0xD8 };
	uint8_t frame[YSF_FRAME_BYTES], ref[90], c1[YSF_CSD_BYTES], c2[YSF_CSD_BYTES], out[YSF_CSD_BYTES];
	uint8_t bits[YSF_VCH_PER_FRAME][AMBE_PARAM_BITS];
	ysf_fec_work_t w;
	ysf_fich_t f;
	bool pn_ok = true;

	for (uint16_t i = 0; i < 160; i++)
		pn_ok &= ysf_pn(i) == ((pn[i / 8] >> (7 - i % 8)) & 1);
	CHECK(pn_ok, "the whitening sequence");
	CHECK(fec_crc_ccitt((const uint8_t *)"123456789", 9) == (uint16_t)~0x31C3, "the CRC-16 check value");
	uint8_t c[11] = "123456789";
	fec_crc_append(c, 9, 0);
	CHECK(c[9] == 0xCE && c[10] == 0x3C && fec_crc_ok(c, 9, 0) && !fec_crc_ok(c, 9, 0xA5A5), "appended high byte first");
	fec_crc_append(c, 9, 0xA55A);
	CHECK(c[9] == 0x6B && c[10] == 0x66 && fec_crc_ok(c, 9, 0xA55A) && !fec_crc_ok(c, 9, 0), "with a mask");
	c[10] ^= 1;
	CHECK(!fec_crc_ok(c, 9, 0xA55A), "a wrong low byte");
	c[10] ^= 1;
	c[9] ^= 0x80;
	CHECK(!fec_crc_ok(c, 9, 0xA55A), "a wrong high byte");

	for (uint8_t k = 0; k < 2; k++) {
		memset(frame, 0, sizeof frame);
		ysf_frame_begin(frame);
		ysf_fich_put(frame, &fich_in[k]);
		hex(fich_ref[k], ref, 25);
		CHECK(!memcmp(frame + 5, ref, 25) && ysf_sync_errs(frame) == 0, "FICH %u as the reference", k);
		CHECK(ysf_fich_get(frame, NULL, &w, &f) == 0 && !memcmp(&f, &fich_in[k], sizeof f), "FICH %u read back", k);
	}

	memset(c1, ' ', sizeof c1);
	memcpy(c1, "ALL", 3);
	memcpy(c1 + 10, "SP9ABC", 6);
	memset(c2, ' ', sizeof c2);
	ysf_csd_put(frame, c1, c2);
	hex(head_ref, ref, 90);
	CHECK(!memcmp(frame + 30, ref, 90), "header payload as the reference");
	CHECK(ysf_csd_get(frame, NULL, 0, &w, out) == 0 && !memcmp(out, c1, 20), "CSD1 read back");
	CHECK(ysf_csd_get(frame, NULL, 1, &w, out) == 0 && !memcmp(out, c2, 20), "CSD2 read back");

	for (uint8_t n = 0; n < YSF_VCH_PER_FRAME; n++)
		for (uint8_t i = 0; i < AMBE_PARAM_BITS; i++)
			bits[n][i] = (uint8_t)(dn_bits[n * AMBE_PARAM_BITS + i] - '0');
	ysf_dch_put(frame, (const uint8_t *)"SP9ABC    ");
	for (uint8_t n = 0; n < YSF_VCH_PER_FRAME; n++)
		ysf_vch_put(frame, n, bits[n]);
	hex(dn_ref, ref, 90);
	CHECK(!memcmp(frame + 30, ref, 90), "DN payload as the reference");
	CHECK(ysf_dch_get(frame, NULL, &w, out) == 0 && !memcmp(out, "SP9ABC    ", 10), "DCH read back");
	for (uint8_t n = 0; n < YSF_VCH_PER_FRAME; n++) {
		uint8_t b[AMBE_PARAM_BITS];

		CHECK(ysf_vch_get(frame, NULL, n, b) == 0 && !memcmp(b, bits[n], sizeof b), "VCH %u read back", n);
	}
}

// ── FEC: hard bit errors, then soft values with noise ──
static void flip(uint8_t *frame, uint16_t from, uint16_t to, uint8_t n)
{
	while (n--) {
		uint16_t b = (uint16_t)(from + rng() % (to - from));

		frame[b >> 3] ^= (uint8_t)(0x80 >> (b & 7));
	}
}

static void testFec(void)
{
	uint8_t frame[YSF_FRAME_BYTES], dch[YSF_DCH_BYTES], out[YSF_DCH_BYTES], bits[AMBE_PARAM_BITS], b[AMBE_PARAM_BITS];
	int8_t soft[YSF_FRAME_SYMS];
	ysf_fec_work_t w;
	ysf_fich_t f, g;
	unsigned fich_ok = 0, dch_ok = 0, vch_ok = 0, soft_fich = 0, hard_fich = 0;

	for (uint16_t it = 0; it < 300; it++) {
		f = (ysf_fich_t){ .fi = 1, .cs = 2, .fn = (uint8_t)(it % 7), .ft = 6, .dt = 2, .dgid = (uint8_t)(it % 100) };
		for (uint8_t i = 0; i < YSF_DCH_BYTES; i++)
			dch[i] = (uint8_t)rng();
		for (uint8_t i = 0; i < AMBE_PARAM_BITS; i++)
			bits[i] = (uint8_t)(rng() & 1);
		memset(frame, 0, sizeof frame);
		ysf_frame_begin(frame);
		ysf_fich_put(frame, &f);
		ysf_dch_put(frame, dch);
		for (uint8_t n = 0; n < YSF_VCH_PER_FRAME; n++)
			ysf_vch_put(frame, n, bits);
		// Six errors in the FICH's 200 bits, six in the frame's payload: the codes take them
		flip(frame, 40, 240, 6);
		flip(frame, 240, 960, 6);
		fich_ok += ysf_fich_get(frame, NULL, &w, &g) >= 0 && !memcmp(&f, &g, sizeof f);
		dch_ok += ysf_dch_get(frame, NULL, &w, out) >= 0 && !memcmp(out, dch, sizeof out);
		vch_ok += ysf_vch_get(frame, NULL, 0, b) >= 0 && !memcmp(b, bits, 27);

		// Soft values: the levels with noise of about half the spacing between them
		memset(frame, 0, sizeof frame);
		ysf_frame_begin(frame);
		ysf_fich_put(frame, &f);
		for (uint16_t s = 0; s < YSF_FRAME_SYMS; s++) {
			int v = 32 * air_sym_level(air_sym_get(frame, s)) + (int)(rng() % 49) - 24 + (int)(rng() % 49) - 24;
			uint8_t d = v >= 64 ? 1 : v >= 0 ? 0 : v > -64 ? 2 : 3;

			soft[s] = (int8_t)(v > 127 ? 127 : v < -127 ? -127 : v);
			air_sym_put(frame, s, d);
		}
		soft_fich += ysf_fich_get(frame, soft, &w, &g) >= 0 && !memcmp(&f, &g, sizeof f);
		hard_fich += ysf_fich_get(frame, NULL, &w, &g) >= 0 && !memcmp(&f, &g, sizeof f);
	}
	CHECK(fich_ok == 300 && dch_ok == 300, "hard errors: FICH %u, DCH %u of 300", fich_ok, dch_ok);
	CHECK(vch_ok >= 290, "hard errors: VCH repeated bits %u of 300", vch_ok);
	CHECK(soft_fich >= hard_fich && soft_fich >= 290, "noise: FICH soft %u, hard %u of 300", soft_fich, hard_fich);
}

// ── The transmit builder through the framer into the call layer, symbol by symbol ──
#define VMAX	200
typedef struct {
	uint8_t starts, updates, ends;
	ysf_call_t call;
	uint8_t voice[VMAX][YSF_VOICE_BYTES];
	uint16_t nvoice;
	uint8_t vw[VMAX][YSF_VW_BYTES];
	uint16_t nvw, vw_errs;
} sink_t;

static void s_start(const ysf_call_t *c, void *ctx) { sink_t *x = ctx; x->starts++; x->call = *c; }
static void s_update(const ysf_call_t *c, void *ctx) { sink_t *x = ctx; x->updates++; x->call = *c; }
static void s_end(void *ctx) { sink_t *x = ctx; x->ends++; }
static void s_voice(const uint8_t v[YSF_VOICE_BYTES], void *ctx)
{
	sink_t *x = ctx;

	if (x->nvoice < VMAX)
		memcpy(x->voice[x->nvoice++], v, YSF_VOICE_BYTES);
}
static void s_vw(const uint8_t v[YSF_VW_BYTES], uint8_t errs, void *ctx)
{
	sink_t *x = ctx;

	x->vw_errs += errs & 15;
	if (x->nvw < VMAX)
		memcpy(x->vw[x->nvw++], v, YSF_VW_BYTES);
}
static ysf_fec_work_t fec_work;
static const ysf_call_sink_t call_sink = { s_start, s_update, s_voice, s_vw, s_end };

static void voice_frame(uint8_t v[YSF_VOICE_BYTES])
{
	uint8_t bits[AMBE_PARAM_BITS];

	for (uint8_t i = 0; i < AMBE_PARAM_BITS; i++)
		bits[i] = (uint8_t)(rng() & 1);
	ambeFecEncode(bits, v);
}

static void testCallThroughFramer(void)
{
	static ysf_call_rx_t rx;
	static ysf_call_tx_t tx;
	static sink_t s;
	static air_framer_t fr;
	static uint8_t fbuf[YSF_FRAME_BYTES], made[40][YSF_VOICE_BYTES], silence[YSF_VOICE_BYTES];
	ysf_tx_id_t id = { .callsign = "n0call", .radio_id = "K7Q2Z", .dgid = 12 };
	uint16_t nmade = 0, total = 0, first;
	uint8_t chunk[36];

	memset(&s, 0, sizeof s);
	voice_frame(silence);
	ysf_call_rx_init(&rx, &call_sink, &s, &fec_work);
	air_framer_init(&fr, &ysf_air_mode, &rx.rx, fbuf, NULL, YSF_FRAME_SYMS);
	ysf_call_tx_begin(&tx, &id);
	while (!ysf_call_tx_done(&tx) && total < 20000) {
		uint16_t n = ysf_call_tx_ready(&tx, &first);
		air_chunk_t c = { .sync_at = -1 };

		if (!n) {
			if (nmade < 40) {
				voice_frame(made[nmade]);
				CHECK(ysf_call_tx_voice(&tx, made[nmade]), "voice taken");
				nmade++;
			} else {
				ysf_call_tx_end(&tx, silence);
			}
			continue;
		}
		if (n > 144)
			n = 144;
		memset(chunk, 0, sizeof chunk);
		air_syms_copy(chunk, 0, ysf_call_tx_syms(&tx), first, n);
		c.nsyms = n;
		c.hard = chunk;
		air_framer_rx(&fr, &c);
		ysf_call_tx_sent(&tx, n);
		total = (uint16_t)(total + n);
	}
	CHECK(ysf_call_tx_done(&tx), "the builder finished");
	// 100 ms of preamble, the header, eight communications frames (40 voice frames), the terminator
	CHECK(total == 11 * YSF_FRAME_SYMS, "symbols sent: %u", total);
	CHECK(s.starts == 1 && s.ends == 1 && !s.call.late, "one call, from its header: starts %u ends %u", s.starts, s.ends);
	CHECK(!strcmp(s.call.src, "N0CALL") && !strcmp(s.call.dst, "*****K7Q2Z") && !strcmp(s.call.src_id, "K7Q2Z") &&
	      s.call.dgid == 12 && s.call.dt == YSF_DT_VD2, "fields: '%s' '%s' '%s' DG-ID %u", s.call.src, s.call.dst,
	      s.call.src_id, s.call.dgid);
	CHECK(s.nvoice == 40, "voice frames heard: %u", s.nvoice);
	for (uint16_t i = 0; i < s.nvoice && i < nmade; i++)
		if (memcmp(s.voice[i], made[i], YSF_VOICE_BYTES)) {
			CHECK(0, "voice frame %u differs", i);
			break;
		}
	CHECK(rx.stats.fich_fail == 0 && rx.stats.dch_fail == 0 && rx.stats.csd_fail == 0, "no channel failed");

	// The DCH a DN transmission carries by FN
	uint8_t d[YSF_DCH_BYTES];

	ysf_dch_content(&id, 0, d);
	CHECK(!memcmp(d, "*****K7Q2Z", 10), "FN 0: destination");
	ysf_dch_content(&id, 1, d);
	CHECK(!memcmp(d, "N0CALL    ", 10), "FN 1: source");
	ysf_dch_content(&id, 5, d);
	CHECK(!memcmp(d, "     K7Q2Z", 10), "FN 5: remarks with the radio ID");
}

// ── A position in a DN call ──
// Frames first..last of a DN call's cycle from src into c, with a position or not. lost: an FN whose DCH does not decode
static void pos_frames(ysf_call_rx_t *c, const char *src, bool pos, uint8_t first, uint8_t last, int8_t lost)
{
	uint8_t frame[YSF_FRAME_BYTES], dch[8][YSF_DCH_BYTES], m[YSF_POS_BYTES];
	ysf_tx_id_t id = { .radio_id = "K7Q2Z" };

	strcpy(id.callsign, src);
	for (uint8_t fn = 0; fn < 8; fn++)
		ysf_dch_content(&id, fn, dch[fn]);
	if (pos) {
		ysf_pos_put(522345000, 210000000, 1, m);
		memcpy(dch[6], m, YSF_DCH_BYTES);
		memcpy(dch[7], m + YSF_DCH_BYTES, YSF_DCH_BYTES);
	}
	for (uint8_t fn = first; fn <= last; fn++) {
		ysf_rx_frame_t rf = { .fich = { .fi = YSF_FI_COMMS, .cs = 2, .cm = 1, .fn = fn, .ft = pos ? 7 : 6,
						.dt = YSF_DT_VD2 }, .hard = frame };

		memset(frame, 0, sizeof frame);
		ysf_frame_begin(frame);
		ysf_fich_put(frame, &rf.fich);
		ysf_dch_put(frame, dch[fn]);
		if (fn == lost)
			for (uint8_t k = 30; k < sizeof frame; k++)
				frame[k] = (uint8_t)rng();
		c->rx.frame(&rf, c->rx.ctx);
	}
}

// A position is its caller's only: calls that follow each other with the terminator and the header between them lost
static void testPosCallers(void)
{
	static const ysf_call_sink_t none = { 0 };
	static ysf_call_rx_t c;

	ysf_call_rx_init(&c, &none, NULL, &fec_work);
	pos_frames(&c, "N1AAA", true, 0, 7, -1);
	CHECK(c.call.has_pos && !strcmp(c.call.src, "N1AAA"), "the first caller's position");
	pos_frames(&c, "N1AAA", true, 0, 7, 1);
	CHECK(c.call.has_pos, "the same caller's next cycle, FN 1 lost: the position stays");
	pos_frames(&c, "N2BBB", false, 0, 6, -1);
	CHECK(c.stats.calls == 1 && !strcmp(c.call.src, "N2BBB") && !c.call.has_pos, "the next caller, without one, has none");
	pos_frames(&c, "N3CCC", true, 0, 7, 1);
	CHECK(!strcmp(c.call.src, "N2BBB") && !c.call.has_pos, "a message whose cycle named nobody is nobody's");
	pos_frames(&c, "N3CCC", true, 0, 7, -1);
	CHECK(!strcmp(c.call.src, "N3CCC") && c.call.has_pos, "the next cycle names its caller: theirs");
	// Joined at FN 5: whose the message is isn't known before the next cycle
	ysf_call_rx_init(&c, &none, NULL, &fec_work);
	pos_frames(&c, "N1AAA", true, 5, 7, -1);
	CHECK(!c.call.has_pos && c.call.src[0] == '\0', "joined late: no position before the caller's name");
	pos_frames(&c, "N1AAA", true, 0, 7, -1);
	CHECK(c.call.has_pos, "and with the name, the position");
}

static void testPos(void)
{
	// ysf-app.md 3's example: 52.2345 N, 0.5 W
	static const uint8_t ex[YSF_POS_BYTES] = { 0x01, 0x22, 0x62, 0x5F, 0x27, 0x55, 0x32, 0x51, 0x54, 0x50, 0x57, 0x76,
						   0x3A, 0x1C, 0x6C, 0x20, 0x1C, 0x20, 0x03, 0x75 };
	static const int32_t lons[] = { 0, 5000000, 95000000, 99999000, 100000000, 999999000, 1000000000, 1055000000,
					1099999000, 1100000000, 1799998000 };
	uint8_t m[YSF_POS_BYTES];
	int32_t la, lo;

	CHECK(ysf_pos_get(ex, &la, &lo) && la == 522345000 && lo == -5000000, "the example reads %d %d", la, lo);
	ysf_pos_put(522345000, -5000000, 1, m);
	// The same but for the model byte, and so the sum
	CHECK(m[4] == 0x2B && m[19] == 0x79, "model %02X, sum %02X", m[4], m[19]);
	m[4] = ex[4];
	m[19] = ex[19];
	CHECK(!memcmp(m, ex, sizeof ex), "the example is written as it is");
	for (uint8_t i = 0; i < sizeof lons / sizeof lons[0]; i++)
		for (int8_t k = 0; k < 4; k++) {
			int32_t a = k & 1 ? -335678000 : 899999000, b = k & 2 ? -lons[i] : lons[i];

			ysf_pos_put(a, b, 7, m);
			la = lo = 0;
			CHECK(m[0] == 7 && ysf_pos_get(m, &la, &lo), "%d %d is whole", a, b);
			// 0.01 minute is 1667 units, rounded: at most half off
			CHECK(abs(la - a) <= 850 && abs(lo - b) <= 850, "%d %d reads %d %d", a, b, la, lo);
		}
	ysf_pos_put(900000000, 1800000000, 1, m);
	CHECK(ysf_pos_get(m, &la, &lo) && la == 900000000 && lo > 1799990000, "the ends of the range: %d %d", la, lo);
	ysf_pos_put(-900000000, -1800000000, 1, m);
	CHECK(ysf_pos_get(m, &la, &lo) && la == -900000000 && lo < -1799990000, "and the other ends: %d %d", la, lo);
	// What isn't a position, whole or in range
	for (uint8_t i = 0; i < YSF_POS_BYTES; i++) {
		memcpy(m, ex, sizeof m);
		m[i] ^= 0x01;
		CHECK(!ysf_pos_get(m, &la, &lo), "byte %u wrong is refused", i);
	}
	static const struct { uint8_t at, v; } bad[] = { { 7, '6' }, { 5, 0x4C }, { 11, 27 }, { 13, 28 + 100 }, { 2, 0x61 }, { 5, 0x59 } };	// (the last: 92 degrees)

	for (uint8_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
		memcpy(m, ex, sizeof m);
		m[19] = (uint8_t)(m[19] + bad[i].v - m[bad[i].at]);
		m[bad[i].at] = bad[i].v;
		CHECK(!ysf_pos_get(m, &la, &lo), "byte %u = %02X is refused", bad[i].at, bad[i].v);
	}
	memset(m, 0xFF, sizeof m);
	CHECK(!ysf_pos_get(m, &la, &lo), "noise is refused");

	// A call with a position: FT 7, FN 0 to 7, heard at the second message of the two cycles too
	static ysf_call_rx_t rx;
	static ysf_call_tx_t tx;
	static sink_t s;
	static air_framer_t fr;
	static uint8_t fbuf[YSF_FRAME_BYTES];
	static ysf_fec_work_t w;
	uint8_t v[YSF_VOICE_BYTES], chunk[36], cut[YSF_FRAME_BYTES];

	for (int8_t lose = -1; lose < 8; lose++) {
		// lose: -1 all heard, 6 or 7 that FN of the first cycle not (the second brings it)
		ysf_tx_id_t id = { .callsign = "N0CALL", .radio_id = "K7Q2Z", .has_pos = true, .lat = 522345000, .lon = -5000000 };
		uint16_t nv = 0, first, frames = 0, with_ft7 = 0;
		uint8_t seq0 = tx.pos_seq, at = 0;
		bool early = false;

		if (lose >= 0 && lose < 6)
			continue;
		memset(&s, 0, sizeof s);
		ysf_call_rx_init(&rx, &call_sink, &s, &fec_work);
		air_framer_init(&fr, &ysf_air_mode, &rx.rx, fbuf, NULL, YSF_FRAME_SYMS);
		ysf_call_tx_begin(&tx, &id);
		while (!ysf_call_tx_done(&tx)) {
			uint16_t n = ysf_call_tx_ready(&tx, &first);
			air_chunk_t c = { .sync_at = -1 };

			if (!n) {
				voice_frame(v);
				if (nv++ < 80)
					ysf_call_tx_voice(&tx, v);
				else
					ysf_call_tx_end(&tx, v);
				continue;
			}
			if (n > 144)
				n = 144;
			if (first == 0) {
				ysf_fich_t f;

				frames++;
				memcpy(cut, ysf_call_tx_syms(&tx), sizeof cut);
				if (frames > 1 && ysf_fich_get(cut, NULL, &w, &f) >= 0 && f.fi == YSF_FI_COMMS) {
					at = f.fn;
					with_ft7 = (uint16_t)(with_ft7 + (f.ft == YSF_FT_DN_POS));
				} else {
					at = 0xFF;
				}
			}
			memset(chunk, 0, sizeof chunk);
			air_syms_copy(chunk, 0, ysf_call_tx_syms(&tx), first, n);
			// the lost frame's payload as noise past its FICH (its DCH fails)
			if (at == (uint8_t)lose && frames <= 10 && first >= 144)
				for (uint8_t k = 0; k < sizeof chunk; k++)
					chunk[k] = (uint8_t)rng();
			c.nsyms = n;
			c.hard = chunk;
			air_framer_rx(&fr, &c);
			ysf_call_tx_sent(&tx, n);
			if (frames == 11 && s.call.has_pos)
				early = true;	// the first cycle's message was whole
		}
		CHECK(with_ft7 == 16, "every communications frame has FT 7: %u", with_ft7);
		CHECK(tx.pos_seq == (uint8_t)(seq0 + 2), "two messages, counted on: %u", tx.pos_seq);
		CHECK(early == (lose < 0), "FN %d lost: the first message %s", lose, early ? "heard" : "not heard");
		CHECK(s.call.has_pos && s.call.lat == 522345000 && s.call.lon == -5000000, "the position heard: %d %d",
		      s.call.lat, s.call.lon);
		CHECK(!strcmp(s.call.src, "N0CALL") && !strcmp(s.call.src_id, "K7Q2Z"), "the fields too");
	}
	{
		ysf_tx_id_t id = { .callsign = "N0CALL", .radio_id = "K7Q2Z" };
		uint8_t d[YSF_DCH_BYTES];

		ysf_dch_content(&id, 6, d);
		CHECK(d[2] == 0x61, "FN 6 without a position is the fixed block");
	}
	testPosCallers();
}

// ── The engine on a provider that gives it what a made-up sender sends ──
static struct {
	air_event_cb_t cb;
	void *ctx;
	uint32_t now;
	bool open;
} pv;

static uint32_t p_fit(const air_profile_t *p) { return p->sym_rate == 4800 ? AIR_FIT_RX | AIR_FIT_TX | AIR_FIT_SOFT : 0; }
static bool p_open(const air_profile_t *p, air_event_cb_t cb, void *ctx)
{
	(void)p;
	pv.cb = cb;
	pv.ctx = ctx;
	pv.open = true;
	return true;
}
static void p_close(void) { pv.open = false; }
static void p_restart(void) { }
static uint32_t p_now(void) { return pv.now; }
static const hal_air_t provider = { .fit = p_fit, .open = p_open, .close = p_close, .rx_restart = p_restart, .now_us = p_now };

// n symbols of buf from first (NULL: noise) to the engine, each with its soft value
static void give(const uint8_t *buf, uint16_t first, uint16_t n)
{
	uint8_t hard[12];
	int8_t soft[48];

	while (n) {
		uint16_t k = n > 48 ? 48 : n;
		air_chunk_t c = { .t_us = pv.now, .nsyms = k, .sync_at = -1, .hard = hard, .soft = soft, .rssi_dbm = -90 };
		air_event_t e = { .kind = AIR_EV_RX, .t_us = pv.now, .chunk = &c };

		memset(hard, 0, sizeof hard);
		for (uint16_t i = 0; i < k; i++) {
			uint8_t d = buf ? air_sym_get(buf, (uint16_t)(first + i)) : (uint8_t)(rng() & 3);

			air_sym_put(hard, i, d);
			soft[i] = (int8_t)(air_sym_level(d) * (AIR_SOFT_OUTER / 3));
		}
		pv.cb(&e, pv.ctx);
		pv.now += (uint32_t)k * 10000u / 48u;
		first = (uint16_t)(first + k);
		n = (uint16_t)(n - k);
	}
}

typedef struct {
	ysf_engine_t e;
	sink_t s;
} radio_t;
static radio_t r;
static ysf_fec_work_t e_work;
static air_softmodem_adapt_t e_adapt;
static const ysf_engine_mem_t e_mem = { &e_work,
#if CONFIG_AIR_RX_ADAPT
	&e_adapt,
#endif
};

static void h_start(const ysf_call_t *c, void *ctx) { s_start(c, &((radio_t *)ctx)->s); }
static void h_update(const ysf_call_t *c, void *ctx) { s_update(c, &((radio_t *)ctx)->s); }
static void h_end(void *ctx) { s_end(&((radio_t *)ctx)->s); }
static void h_voice(const uint8_t v[YSF_VOICE_BYTES], void *ctx) { s_voice(v, &((radio_t *)ctx)->s); }
static void h_vw(const uint8_t v[YSF_VW_BYTES], uint8_t errs, void *ctx) { s_vw(v, errs, &((radio_t *)ctx)->s); }
static const ysf_engine_hooks_t hooks = { h_start, h_update, h_voice, h_vw, h_end };

static uint8_t made[VMAX][YSF_VW_BYTES];
static uint16_t nmade;

static void begin(uint8_t dgid, const ysf_engine_hooks_t *h)
{
	const ysf_engine_cfg_t c = { .rx_dgid = dgid };

	memset(&r, 0, sizeof r);
	CHECK(ysf_engine_begin(&r.e, &provider, &c, h, &r, &e_mem), "the engine begins");
	give(NULL, 0, 700);
}

// A call of frames voice frames, its first skip symbols never heard; cut: the signal goes after that many symbols (0: whole)
static void over(uint16_t frames, bool vw, uint8_t dgid, uint32_t skip, uint32_t cut)
{
	static ysf_call_tx_t tx;
	ysf_tx_id_t id = { .callsign = "N0CALL", .radio_id = "K7Q2Z", .dgid = dgid, .vw = vw };
	uint8_t quiet[YSF_VW_BYTES] = { 0xD8 };
	uint32_t at = 0;
	uint16_t first;

	nmade = 0;
	if (!vw)
		voice_frame(quiet);
	ysf_call_tx_begin(&tx, &id);
	while (!ysf_call_tx_done(&tx) && (!cut || at < cut)) {
		uint16_t n = ysf_call_tx_ready(&tx, &first);

		if (!n) {
			if (nmade < frames) {
				if (vw)
					for (uint8_t i = 0; i < YSF_VW_BYTES; i++)
						made[nmade][i] = (uint8_t)rng();
				else
					voice_frame(made[nmade]);
				ysf_call_tx_voice(&tx, made[nmade++]);
			} else {
				ysf_call_tx_end(&tx, quiet);
			}
			continue;
		}
		if (at >= skip)
			give(ysf_call_tx_syms(&tx), first, n);
		else
			give(NULL, 0, n);
		at += n;
		ysf_call_tx_sent(&tx, n);
	}
	give(NULL, 0, 3000);
}

// What was heard is what was made, in order from its first; returns how many were left out before it, -1: not in order
static int order(bool vw)
{
	uint16_t n = vw ? r.s.nvw : r.s.nvoice, k = 0, len = vw ? YSF_VW_BYTES : YSF_VOICE_BYTES;

#define HEARD(i) (vw ? r.s.vw[i] : r.s.voice[i])
	while (n && k < nmade && memcmp(HEARD(0), made[k], len))
		k++;
	for (uint16_t i = 0; i < n && k + i < nmade; i++)
		if (memcmp(HEARD(i), made[k + i], len))
			return -1;
	return n ? k : -1;
}

static void testEngine(void)
{
	ysf_engine_view_t v;
	ysf_engine_hooks_t no_vw = hooks;

	no_vw.rx_vw = NULL;
	CHECK(ysf_engine_fit(&provider) == (AIR_FIT_RX | AIR_FIT_SOFT) && ysf_engine_fit(NULL) == 0, "fit: it receives and never sends");
	for (uint8_t vw = 0; vw < 2; vw++) {
		begin(0, &hooks);
		CHECK(r.s.starts == 0, "noise starts no call");
		over(vw ? 42 : 40, vw, 12, 0, 0);
		ysf_engine_view(&r.e, &v);
		CHECK(r.s.starts == 1 && r.s.ends == 1 && !v.rx.late && !v.rx_active && v.rx_calls == 1 && v.rx.dgid == 12 &&
		      !strcmp(v.rx.src, "N0CALL") && !strcmp(v.rx.src_id, "K7Q2Z"), "vw %u: one call, '%s' '%s'", vw, v.rx.src, v.rx.src_id);
		CHECK((vw ? r.s.nvw : r.s.nvoice) == nmade && order(vw) == 0, "vw %u: voice heard %u %u of %u", vw, r.s.nvoice, r.s.nvw, nmade);

		// Joined late: voice at once; the caller from the DCH, in VW from the terminator
		begin(0, &hooks);
		over(vw ? 72 : 70, vw, 0, 3 * YSF_FRAME_SYMS + 100, 0);
		ysf_engine_view(&r.e, &v);
		CHECK(r.s.starts == 1 && r.s.ends == 1 && v.rx.late && order(vw) > 0 && order(vw) <= 10 && !strcmp(v.rx.src, "N0CALL"),
		      "vw %u: late entry: starts %u from %d '%s'", vw, r.s.starts, order(vw), v.rx.src);

		// The signal goes without an end: the call ends half a second later, and the next is heard
		begin(0, &hooks);
		over(60, vw, 0, 0, 8 * YSF_FRAME_SYMS);
		CHECK(r.s.starts == 1 && r.s.ends == 1, "vw %u: a lost signal ends the call: %u %u", vw, r.s.starts, r.s.ends);
		over(20, vw, 0, 0, 0);
		CHECK(r.s.starts == 2 && r.s.ends == 2, "vw %u: and the next is heard: %u %u", vw, r.s.starts, r.s.ends);

		// The DG-ID: another one is seen, not played; changed while it runs, it plays
		begin(44, &hooks);
		over(20, vw, 33, 0, 0);
		ysf_engine_view(&r.e, &v);
		CHECK(r.s.starts == 0 && r.s.nvoice + r.s.nvw == 0 && v.rx_calls == 1 && v.rx.dgid == 33, "vw %u: DG-ID 33 to 44", vw);
		ysf_engine_set(&r.e, &(ysf_engine_cfg_t){ .rx_dgid = 33 });
		over(20, vw, 33, 0, 0);
		CHECK(r.s.starts == 1 && r.s.ends == 1 && r.s.nvoice + r.s.nvw >= 20, "vw %u: DG-ID 33 to 33", vw);
	}
	begin(0, &no_vw);
	over(20, true, 0, 0, 0);
	ysf_engine_view(&r.e, &v);
	CHECK(r.s.starts == 0 && r.s.nvw == 0 && v.rx_calls == 1 && v.rx.dt == YSF_DT_VW, "no full-rate decoder: seen, not played");
	ysf_engine_end(&r.e);
	CHECK(!pv.open, "the provider is closed");
}

// ── VW (ysf.md 3.5, 4.1) ──
static void hex_bytes(const char *h, uint8_t *out)
{
	for (; *h; h += 2)
		sscanf(h, "%2hhx", out++);
}

// The channels against ysf-air.md 12's made-up vectors, and errors
static void testVwChannels(void)
{
	static const struct { const char *in, *air; } V[2] = {
		{ "101112131415161718191a", "4e60b648e04434367ee14e3a7f97bbdd8ce9" },
		{ "5a3c96f00f69c3a5817e42", "0b8114f8cc43667db22fb6de15e4818b147d" },
	};
	uint8_t frame[YSF_FRAME_BYTES], in[YSF_VW_BYTES], air[45], out[YSF_CSD_BYTES];
	ysf_fec_work_t w;

	memset(frame, 0xFF, sizeof frame);
	for (uint8_t n = 0; n < YSF_VCH_PER_FRAME; n++) {
		hex_bytes(V[n & 1].in, in);
		hex_bytes(V[n & 1].air, air);
		ysf_vw_put(frame, n, in);
		CHECK(!memcmp(frame + 30 + 18 * n, air, 18), "VW frame %u on air", n);
	}
	for (uint8_t n = 0; n < YSF_VCH_PER_FRAME; n++) {
		hex_bytes(V[n & 1].in, in);
		CHECK(ysf_vw_get(frame, n, out) == 0 && !memcmp(in, out, YSF_VW_BYTES), "VW frame %u back", n);
		// Three errors far apart on air: in different words
		frame[30 + 18 * n] ^= 0x80;
		frame[30 + 18 * n + 6] ^= 0x10;
		frame[30 + 18 * n + 12] ^= 0x02;
		CHECK((ysf_vw_get(frame, n, out) & 15) == 3 && !memcmp(in, out, YSF_VW_BYTES), "VW frame %u, three errors", n);
	}
	uint8_t csd3[YSF_CSD_BYTES];
	ysf_tx_id_t id = { .callsign = "N0CALL", .radio_id = "ABCDE" };

	ysf_csd3(&id, csd3);
	CHECK(!memcmp(csd3, "               ABCDE", YSF_CSD_BYTES), "CSD3's content");
	memset(frame, 0xFF, sizeof frame);
	ysf_csd3_put(frame, csd3);
	hex_bytes("df2363cd11607f1c859da85aba435f1014be7c5ff77fb821fbf2c63dc0ab84251e4439641373c273fbd5891330", air);
	CHECK(!memcmp(frame + 30, air, 45), "CSD3 on air");
	for (uint8_t i = 0; i < 9; i++)
		CHECK(frame[75 + i] == 0, "the pad");
	CHECK(frame[84] == 0xFF && frame[29] == 0xFF, "nothing else touched");
	frame[31] ^= 0x40;
	frame[60] ^= 0x01;
	CHECK(ysf_csd3_get(frame, NULL, &w, out) >= 0 && !memcmp(out, csd3, sizeof out), "CSD3 back, two errors");
}

static const uint8_t silence_vw[YSF_VW_BYTES] = { 0xD8 };

// The transmitter's FICH by frame, and frames whose FICH is lost: CSD3's place only right after the header
static void testVwPattern(void)
{
	static ysf_call_tx_t tx;
	static ysf_call_rx_t rx;
	static sink_t s;
	ysf_tx_id_t id = { .callsign = "N0CALL", .radio_id = "K7Q2Z", .vw = true };
	static const struct { uint8_t fi, fn, ft; } WANT[6] = { { 0, 0, 0 }, { 1, 0, 1 }, { 1, 1, 1 }, { 1, 0, 0 }, { 1, 0, 0 }, { 2, 0, 0 } };
	ysf_fec_work_t w;
	uint8_t v[YSF_VW_BYTES] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
	uint16_t first;

	for (uint8_t lose = 0; lose < 2; lose++) {
		memset(&s, 0, sizeof s);
		ysf_call_rx_init(&rx, &call_sink, &s, &fec_work);
		ysf_call_tx_begin(&tx, &id);
		ysf_call_tx_sent(&tx, YSF_FRAME_SYMS);		// the preamble
		for (uint8_t k = 0; k < 6; k++) {
			ysf_rx_frame_t rf = { .hard = ysf_call_tx_syms(&tx) };

			while (ysf_call_tx_wants_voice(&tx))
				CHECK(ysf_call_tx_voice(&tx, v), "taken");
			CHECK(ysf_call_tx_ready(&tx, &first) == YSF_FRAME_SYMS, "frame %u whole", k);
			CHECK(ysf_fich_get(tx.frame, NULL, &w, &rf.fich) == 0 && rf.fich.fi == WANT[k].fi && rf.fich.fn == WANT[k].fn &&
			      rf.fich.ft == WANT[k].ft && rf.fich.dt == YSF_DT_VW && rf.fich.cm == 1 && rf.fich.cs == 2,
			      "frame %u: FI %u FN %u FT %u", k, rf.fich.fi, rf.fich.fn, rf.fich.ft);
			if (lose && k >= 1 && k <= 3)
				rf.fich_errs = -1;
			rx.rx.frame(&rf, &rx);
			if (k == 4)
				ysf_call_tx_end(&tx, silence_vw);
			ysf_call_tx_sent(&tx, YSF_FRAME_SYMS);
		}
		CHECK(s.nvw == 17 && s.vw_errs == 0 && !strcmp(s.call.src_id, "K7Q2Z"), "lose %u: %u voice frames, '%s'", lose, s.nvw,
		      s.call.src_id);
	}
}

// ── A call with a position (FT 7): frames without their FICH are placed by its own cycle; a radio ID with lower case ──
static char fx_src[YSF_CS_LEN + 1], fx_dst[YSF_CS_LEN + 1], fx_id[YSF_ID_LEN + 1];

static void fx_update(const ysf_call_t *c, void *ctx)
{
	(void)ctx;
	strcpy(fx_src, c->src);
	strcpy(fx_dst, c->dst);
	strcpy(fx_id, c->src_id);
}

static void testLongCycle(void)
{
	static const char dch[8][YSF_DCH_BYTES + 1] = { "*****aB3dE", "N0CALL    ", "          ", "          ", "          ",
							"     aB3dE", "0123456789", "ABCDEFGHIJ" };
	static const ysf_call_sink_t sink = { .update = fx_update };
	static ysf_call_rx_t c;
	uint8_t frame[YSF_FRAME_BYTES];

	fx_src[0] = fx_dst[0] = fx_id[0] = '\0';
	ysf_call_rx_init(&c, &sink, NULL, &fec_work);
	for (uint8_t k = 0; k < 24; k++) {
		uint8_t fn = k % 8;
		ysf_rx_frame_t rf = { .fich = { .fi = YSF_FI_COMMS, .cs = 2, .cm = 1, .fn = fn, .ft = 7, .dt = YSF_DT_VD2 } };

		memset(frame, 0, sizeof frame);
		ysf_frame_begin(frame);
		ysf_fich_put(frame, &rf.fich);
		ysf_dch_put(frame, (const uint8_t *)dch[fn]);
		rf.hard = frame;
		if (k >= 8 && fn >= 6)
			rf.fich_errs = -1;	// from the second cycle on, FN 6 and 7 lose their FICH
		c.rx.frame(&rf, c.rx.ctx);
	}
	CHECK(!strcmp(fx_src, "N0CALL") && !strcmp(fx_dst, "*****aB3dE"), "FT 7, FN 6 and 7 without a FICH: src '%s' dst '%s'",
	      fx_src, fx_dst);
	CHECK(!strcmp(fx_id, "aB3dE"), "a radio ID with lower case: '%s'", fx_id);

	// The next call: a header whose CSD doesn't decode, its first frame (FN 0) without its FICH. It is FN 0, whatever
	// FN the last call was at
	{
		ysf_rx_frame_t rf = { .fich = { .fi = YSF_FI_HEADER, .cs = 2, .cm = 1, .ft = 6, .dt = YSF_DT_VD2 } };

		c.next_fn = 1;
		fx_src[0] = fx_dst[0] = '\0';
		memset(frame, 0x5A, sizeof frame);
		rf.hard = frame;
		c.rx.frame(&rf, c.rx.ctx);
		CHECK(c.stats.csd_fail == 1, "the header's CSD fails: %u", (unsigned)c.stats.csd_fail);
		memset(frame, 0, sizeof frame);
		ysf_frame_begin(frame);
		rf.fich.fi = YSF_FI_COMMS;
		ysf_dch_put(frame, (const uint8_t *)dch[0]);
		rf.fich_errs = -1;
		c.rx.frame(&rf, c.rx.ctx);
		CHECK(!strcmp(fx_dst, "*****aB3dE") && fx_src[0] == '\0', "FN 0 after a lost CSD: src '%s' dst '%s'", fx_src, fx_dst);
	}
}

// ── V/D mode 1 (DT 0), received: its DCH by FN (CSD1, CSD2, CSD3, data) and its voice frames as sent ──
// One frame into c: FN fn of a cycle ending at ft with the DCH d and voice frames v[5], or a header or terminator with
// CSD1 d. fich_errs -1: its FICH lost, placed by the call's order
static void vd1_frame(ysf_call_rx_t *c, uint8_t fi, uint8_t fn, uint8_t ft, const uint8_t *d,
		      uint8_t v[YSF_VCH_PER_FRAME][YSF_VOICE_BYTES], int8_t fich_errs)
{
	static uint8_t frame[YSF_FRAME_BYTES];
	uint8_t sp[YSF_CSD_BYTES];
	ysf_rx_frame_t rf = { .fich = { .fi = fi, .cs = 2, .fn = fn, .ft = ft, .dt = YSF_DT_VD1, .dgid = 7 },
			      .fich_errs = fich_errs, .hard = frame };

	memset(frame, 0, sizeof frame);
	memset(sp, ' ', sizeof sp);
	ysf_frame_begin(frame);
	ysf_fich_put(frame, &rf.fich);
	if (fi != YSF_FI_COMMS) {
		ysf_csd_put(frame, d, sp);
	} else {
		for (uint8_t n = 0; n < YSF_VCH_PER_FRAME; n++)
			ysf_vd1_put(frame, n, v[n]);
		ysf_vd1_dch_put(frame, d);
	}
	c->rx.frame(&rf, c->rx.ctx);
}

static void testVd1(void)
{
	static ysf_call_rx_t rx;
	static sink_t s;
	static uint8_t frame[YSF_FRAME_BYTES], v[YSF_VCH_PER_FRAME][YSF_VOICE_BYTES], got[YSF_VOICE_BYTES];
	static ysf_fec_work_t w;
	uint8_t cyc[3][YSF_VD1_DCH_BYTES], d[YSF_VD1_DCH_BYTES], back[YSF_VD1_DCH_BYTES];
	uint16_t sent = 0, ok = 0;

	// The channels: the voice frames and the DCH share each block, and neither touches the other
	for (uint8_t i = 0; i < YSF_VD1_DCH_BYTES; i++)
		d[i] = (uint8_t)rng();
	memset(frame, 0, sizeof frame);
	for (uint8_t n = 0; n < YSF_VCH_PER_FRAME; n++) {
		voice_frame(v[n]);
		ysf_vd1_put(frame, n, v[n]);
	}
	ysf_vd1_dch_put(frame, d);
	for (uint8_t n = 0; n < YSF_VCH_PER_FRAME; n++) {
		ysf_vd1_get(frame, n, got);
		ok += !memcmp(got, v[n], YSF_VOICE_BYTES);
	}
	CHECK(ok == 5 && ysf_vd1_dch_get(frame, NULL, &w, back) == 0 && !memcmp(back, d, sizeof d),
	      "V/D mode 1 channels: voice %u of 5, DCH back", ok);

	memcpy(cyc[0], "*****K7Q2ZN1ABC     ", YSF_VD1_DCH_BYTES);
	memset(cyc[1], ' ', YSF_VD1_DCH_BYTES);
	memcpy(cyc[2], "               K7Q2Z", YSF_VD1_DCH_BYTES);

	// A call from its header: the callsigns from CSD1 and the DCH, the radio ID from CSD3, every voice frame as sent
	memset(&s, 0, sizeof s);
	ysf_call_rx_init(&rx, &call_sink, &s, &fec_work);
	vd1_frame(&rx, YSF_FI_HEADER, 0, 0, (const uint8_t *)"ALL       N1ABC     ", NULL, 0);
	ok = 0;
	for (uint8_t k = 0; k < 6; k++) {
		for (uint8_t n = 0; n < YSF_VCH_PER_FRAME; n++)
			voice_frame(v[n]);
		vd1_frame(&rx, YSF_FI_COMMS, k % 3, 2, cyc[k % 3], v, 0);
		for (uint8_t n = 0; n < YSF_VCH_PER_FRAME; n++, sent++)
			ok += sent < s.nvoice && !memcmp(s.voice[sent], v[n], YSF_VOICE_BYTES);
	}
	CHECK(s.starts == 1 && !s.call.late && s.call.dt == YSF_DT_VD1 && s.call.dgid == 7 &&
	      !strcmp(s.call.src, "N1ABC") && !strcmp(s.call.src_id, "K7Q2Z"), "V/D mode 1 call: '%s' '%s' DG-ID %u",
	      s.call.src, s.call.src_id, s.call.dgid);
	CHECK(ok == 30 && s.nvoice == 30 && rx.stats.vd1 == 30 && rx.stats.vd1_bits == 0 && rx.stats.vd1_bad == 0 &&
	      rx.stats.voice_held == 0 && rx.stats.dch_fail == 0, "V/D mode 1 voice: %u as sent of %u, held %u", ok,
	      s.nvoice, rx.stats.voice_held);

	// A frame whose FICH is lost: the next FN's DCH, its voice played
	for (uint8_t n = 0; n < YSF_VCH_PER_FRAME; n++)
		voice_frame(v[n]);
	vd1_frame(&rx, YSF_FI_COMMS, 0, 2, cyc[0], v, -1);
	CHECK(s.nvoice == 35 && !memcmp(s.voice[34], v[4], YSF_VOICE_BYTES), "V/D mode 1, FICH lost: voice %u",
	      s.nvoice);

	// A voice frame's bits hit: counted, and handed on as heard (the vocoder corrects it)
	for (uint8_t n = 0; n < YSF_VCH_PER_FRAME; n++)
		voice_frame(v[n]);
	v[0][0] ^= 0xC0;	// two bits of the first Golay word (ambeFec.h: air bits 0 and 1)
	vd1_frame(&rx, YSF_FI_COMMS, 1, 2, cyc[1], v, 0);
	CHECK(rx.stats.vd1_bits == 2 && rx.stats.vd1_bad == 0 && !memcmp(s.voice[35], v[0], YSF_VOICE_BYTES),
	      "V/D mode 1, two bits hit: %u corrected", rx.stats.vd1_bits);

	// The sender turns to V/D mode 2 and back in one call (ysf.md 4.3): one call, the voice goes on
	pos_frames(&rx, "N1ABC", false, 0, 6, -1);
	for (uint8_t n = 0; n < YSF_VCH_PER_FRAME; n++)
		voice_frame(v[n]);
	vd1_frame(&rx, YSF_FI_COMMS, 0, 2, cyc[0], v, 0);
	CHECK(s.starts == 1 && s.ends == 0 && s.nvoice == 80 && s.call.dt == YSF_DT_VD1 && rx.stats.voice_held == 0,
	      "V/D mode 1 and 2 in one call: starts %u voice %u held %u", s.starts, s.nvoice, rx.stats.voice_held);
	vd1_frame(&rx, YSF_FI_TERM, 0, 0, (const uint8_t *)"ALL       N1ABC     ", NULL, 0);
	CHECK(s.ends == 1, "V/D mode 1: the terminator ends the call");

	// Joined late, without a header: the callsign at FN 0, the radio ID at FN 2
	memset(&s, 0, sizeof s);
	ysf_call_rx_init(&rx, &call_sink, &s, &fec_work);
	for (uint8_t fn = 1; fn <= 2; fn++)
		vd1_frame(&rx, YSF_FI_COMMS, fn, 2, cyc[fn], v, 0);
	CHECK(s.starts == 1 && s.call.late && !s.call.src[0] && !strcmp(s.call.src_id, "K7Q2Z") && s.nvoice == 10,
	      "V/D mode 1 late: the radio ID '%s' first, voice %u", s.call.src_id, s.nvoice);
	vd1_frame(&rx, YSF_FI_COMMS, 0, 2, cyc[0], v, 0);
	CHECK(!strcmp(s.call.src, "N1ABC") && !strcmp(s.call.dst, "*****K7Q2Z"), "V/D mode 1 late: then '%s'",
	      s.call.src);
}

// ── Test frames (FI 3): no call, no voice, no data; a call that turns into them ends after four (ysf.md 4.3) ──
static void test_frame(ysf_call_rx_t *c, uint8_t dt)
{
	static uint8_t frame[YSF_FRAME_BYTES];
	uint8_t v[YSF_VOICE_BYTES];
	ysf_rx_frame_t rf = { .fich = { .fi = YSF_FI_TEST, .cs = 2, .ft = 6, .dt = dt }, .hard = frame };

	memset(frame, 0, sizeof frame);
	ysf_frame_begin(frame);
	ysf_fich_put(frame, &rf.fich);
	voice_frame(v);
	for (uint8_t n = 0; n < YSF_VCH_PER_FRAME; n++)
		ysf_vd1_put(frame, n, v);
	c->rx.frame(&rf, c->rx.ctx);
}

static void testTestFrames(void)
{
	static ysf_call_rx_t rx;
	static sink_t s;

	// Alone, of any DT: nothing starts
	memset(&s, 0, sizeof s);
	ysf_call_rx_init(&rx, &call_sink, &s, &fec_work);
	for (uint8_t dt = 0; dt < 4; dt++)
		test_frame(&rx, dt);
	CHECK(s.starts == 0 && s.nvoice == 0 && !rx.active && rx.stats.data_frames == 0,
	      "test frames alone: starts %u voice %u data %u", s.starts, s.nvoice, rx.stats.data_frames);

	// Inside a DN call: three leave it running, its voice going on after them
	pos_frames(&rx, "N1ABC", false, 0, 3, -1);
	for (uint8_t k = 0; k < 3; k++)
		test_frame(&rx, k == 1 ? YSF_DT_DATA : YSF_DT_VD1);
	pos_frames(&rx, "N1ABC", false, 4, 6, -1);
	CHECK(s.starts == 1 && s.ends == 0 && rx.active && s.nvoice == 35 && rx.stats.vd1 == 0,
	      "three test frames in a call: starts %u ends %u voice %u", s.starts, s.ends, s.nvoice);

	// Four in a row end it, and a call after them is a new one
	for (uint8_t k = 0; k < 4; k++)
		test_frame(&rx, YSF_DT_VD2);
	CHECK(s.ends == 1 && !rx.active && s.nvoice == 35, "four test frames end the call: ends %u voice %u", s.ends,
	      s.nvoice);
	pos_frames(&rx, "N1ABC", false, 0, 1, -1);
	CHECK(s.starts == 2 && rx.active && s.call.late, "a call after the test frames: starts %u", s.starts);
}

int main(void)
{
	testReference();
	testFec();
	testCallThroughFramer();
	testPos();
	testVd1();
	testTestFrames();
	testLongCycle();
	testEngine();
	testVwChannels();
	testVwPattern();
	printf("# ysfTest %s (%d checks, %d failures)\n", failures ? "FAILED" : "PASSED", checks, failures);
	return failures != 0;
}
