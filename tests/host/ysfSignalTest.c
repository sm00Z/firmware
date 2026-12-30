// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The sm00Z Authors
// YSF from the air to the voice: whole transmissions through the channel model (airModel.h), the soft modem as a radio
// runs it and the YSF engine. Clean, with noise, off frequency, with a CTCSS tone or a DCS code under the signal, the
// upper band cut as a repeater does, joined late, and calls one after the other. It counts the voice frames heard as sent.
// With an argument it prints the table of weak signals over that many runs
#include <stdio.h>

#include "airModel.h"
#include "ysf/ysf_engine.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// ── The provider: the soft modem on the modeled tap ──
static air_softmodem_t modem;
static air_event_cb_t pcb;
static void *pctx;
static bool opened;
static bool level_known;

static uint32_t p_fit(const air_profile_t *p) { (void)p; return AIR_FIT_RX | AIR_FIT_SOFT; }
static void on_chunk(const air_chunk_t *c, void *ctx)
{
	air_event_t e = { .kind = AIR_EV_RX, .t_us = c->t_us, .chunk = c };

	(void)ctx;
	pcb(&e, pctx);
}
static bool p_open(const air_profile_t *p, air_event_cb_t cb, void *ctx)
{
	pcb = cb;
	pctx = ctx;
	opened = air_softmodem_rx_open(&modem, p, 8000, level_known ? 2000 : 0, 0, on_chunk, NULL);
	return opened;
}
static void p_close(void) { opened = false; }
static void p_restart(void) { air_softmodem_rx_reset(&modem); }
static uint32_t p_now(void) { return 0; }
static const hal_air_t provider = { .fit = p_fit, .open = p_open, .close = p_close, .rx_restart = p_restart, .now_us = p_now };

// ── What is heard ──
#define VMAX	400
static struct {
	unsigned starts, ends, n, bad_bits;
	uint8_t v[VMAX][YSF_VW_BYTES];
	ysf_call_t call;
} got;
static uint8_t made[VMAX][YSF_VW_BYTES];
static unsigned nmade;
static bool is_vw;

static void h_start(const ysf_call_t *c, void *ctx) { (void)ctx; got.starts++; got.call = *c; }
static void h_update(const ysf_call_t *c, void *ctx) { (void)ctx; got.call = *c; }
static void h_end(void *ctx) { (void)ctx; got.ends++; }
static void h_voice(const uint8_t v[YSF_VOICE_BYTES], void *ctx)
{
	(void)ctx;
	if (got.n < VMAX)
		memcpy(got.v[got.n++], v, YSF_VOICE_BYTES);
}
static void h_vw(const uint8_t v[YSF_VW_BYTES], uint8_t errs, void *ctx)
{
	(void)ctx;
	got.bad_bits += errs & 15;
	if (got.n < VMAX)
		memcpy(got.v[got.n++], v, YSF_VW_BYTES);
}
static const ysf_engine_hooks_t hooks = { h_start, h_update, h_voice, h_vw, h_end };

static ysf_engine_t eng;
static ysf_fec_work_t work;
static air_softmodem_adapt_t adapt;

// Voice frames heard as sent, in their order (a frame lost or changed costs itself only)
static unsigned right(void)
{
	unsigned len = is_vw ? YSF_VW_BYTES : YSF_VOICE_BYTES, ok = 0, at = 0;

	for (unsigned i = 0; i < got.n; i++)
		for (unsigned k = at; k < nmade; k++)
			if (!memcmp(got.v[i], made[k], len)) {
				ok++;
				at = k + 1;
				break;
			}
	return ok;
}

// ── A transmission's symbols into the air: `lead` random ones before it, and after it ──
static void air_noise(unsigned n)
{
	while (n-- && air_n < SYMS_MAX)
		air[air_n++] = (uint8_t)(rng() & 3);
}

static void transmission(unsigned frames, bool vw, unsigned skip)
{
	static ysf_call_tx_t tx;
	ysf_tx_id_t id = { .callsign = "N0CALL", .radio_id = "K7Q2Z", .dgid = 5, .vw = vw };
	uint8_t quiet[YSF_VW_BYTES] = { 0xD8 }, bits[AMBE_PARAM_BITS];
	uint16_t first, n;
	unsigned at = 0;

	is_vw = vw;
	nmade = 0;
	if (!vw) {
		memset(bits, 0, sizeof bits);
		ambeFecEncode(bits, quiet);
	}
	ysf_call_tx_begin(&tx, &id);
	while (!ysf_call_tx_done(&tx)) {
		n = ysf_call_tx_ready(&tx, &first);
		if (!n) {
			if (nmade < frames) {
				if (vw) {
					fill(made[nmade], YSF_VW_BYTES);
				} else {
					for (unsigned i = 0; i < AMBE_PARAM_BITS; i++)
						bits[i] = (uint8_t)(rng() & 1);
					ambeFecEncode(bits, made[nmade]);
				}
				ysf_call_tx_voice(&tx, made[nmade++]);
			} else {
				ysf_call_tx_end(&tx, quiet);
			}
			continue;
		}
		for (unsigned i = 0; i < n; i++, at++)
			if (at >= skip && air_n < SYMS_MAX)
				air[air_n++] = air_sym_get(ysf_call_tx_syms(&tx), (uint16_t)(first + i));
		ysf_call_tx_sent(&tx, n);
	}
}

// What the receiver does with the tap: from its opening to the end
static void listen(uint8_t dgid)
{
	const ysf_engine_mem_t mem = { &work,
#if CONFIG_AIR_RX_ADAPT
		&adapt,
#endif
	};
	const ysf_engine_cfg_t cfg = { .rx_dgid = dgid };

	memset(&got, 0, sizeof got);
	CHECK(ysf_engine_begin(&eng, &provider, &cfg, &hooks, NULL, &mem), "the engine begins");
	for (uint32_t i = 0; i < tap_n; i += 256)
		air_softmodem_rx(&modem, tap + i, (uint16_t)(tap_n - i < 256 ? tap_n - i : 256), (uint32_t)((uint64_t)i * 1000000 / 8000));
	ysf_engine_end(&eng);
}

// A low tone (tone > 0, Hz) or DCS-like square wave (tone < 0) of amplitude a counts added to the tap
static void add_tone(double f, double a)
{
	for (uint32_t i = 0; i < tap_n; i++) {
		double v = tap[i] + a * sin(2 * M_PI * f * i / 8000);

		tap[i] = (int16_t)lround(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
	}
}

// Noise as an FM discriminator gives it, rising with the frequency: the difference of white noise
static void add_fm_noise(double sigma)
{
	double before = gauss();

	for (uint32_t i = 0; i < tap_n; i++) {
		double g = gauss(), v = tap[i] + sigma * (g - before) / sqrt(2);

		before = g;
		tap[i] = (int16_t)lround(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
	}
}

static void one(bool vw, double hi, double off, double white, double fm, double tone, double tone_a)
{
	air_n = 0;
	air_noise(300);
	transmission(vw ? 97 : 95, vw, 0);
	air_noise(300);
	modulate(&ysf_air_mode.profile, 0);
	sample_tap(8000, rng() % 30, hi, 2000, off, white);
	if (fm > 0)
		add_fm_noise(fm);
	if (tone > 0)
		add_tone(tone, tone_a);
	listen(0);
}

static void testClean(void)
{
	for (unsigned k = 0; k < 8; k++) {
		bool vw = k & 1;

		level_known = k & 2;
		one(vw, k & 4 ? 2800 : 3600, k & 4 ? -900 : 300, 60, 0, 0, 0);
		CHECK(got.starts == 1 && got.ends == 1 && !strcmp(got.call.src, "N0CALL") && !strcmp(got.call.src_id, "K7Q2Z") &&
		      got.call.dgid == 5 && got.call.dt == (vw ? YSF_DT_VW : YSF_DT_VD2), "clean %u: starts %u ends %u '%s'", k, got.starts,
		      got.ends, got.call.src);
		CHECK(got.n >= nmade && right() == nmade, "clean %u: %u of %u right, %u heard", k, right(), nmade, got.n);
	}
	level_known = true;
}

// Tones, codes and a cut band: most voice as sent, the caller named
static void testHard(void)
{
	static const struct { const char *what; double hi, white, fm, tone, a; unsigned least; } T[] = {
		{ "100.0 Hz under it", 3600, 150, 0, 100.0, 720, 92 },
		{ "67.0 Hz under it", 3600, 150, 0, 67.0, 720, 92 },
		{ "250.3 Hz under it", 3600, 150, 0, 250.3, 720, 92 },
		{ "the band cut to 2300 Hz", 2300, 150, 0, 0, 0, 92 },
		{ "noise", 3600, 0, 500, 0, 0, 92 },
	};

	for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++) {
		one(false, T[i].hi, 200, T[i].white, T[i].fm, T[i].tone, T[i].a);
		CHECK(got.starts == 1 && right() >= T[i].least && !strcmp(got.call.src, "N0CALL"), "DN, %s: starts %u, %u of %u right", T[i].what,
		      got.starts, right(), nmade);
	}
}

// Joined late: voice within three frames of the call; and two calls 100 ms apart, both whole
static void testOrder(void)
{
	for (unsigned vw = 0; vw < 2; vw++) {
		air_n = 0;
		transmission(vw ? 97 : 95, vw, 480 * 4 + 217);
		air_noise(300);
		modulate(&ysf_air_mode.profile, 20);
		sample_tap(8000, 11, 3600, 2000, 300, 100);
		listen(0);
		CHECK(got.starts == 1 && got.call.late && right() >= nmade - 30, "vw %u late: starts %u, %u of %u right", vw, got.starts, right(),
		      nmade);
		air_n = 0;
		air_noise(300);
		transmission(30, vw, 0);
		air_noise(480);
		transmission(30, vw, 0);
		air_noise(300);
		modulate(&ysf_air_mode.profile, -20);
		sample_tap(8000, 3, 3600, 2000, 300, 100);
		listen(0);
		CHECK(got.starts == 2 && got.ends == 2 && got.n >= 60, "vw %u twice: starts %u ends %u, %u heard", vw, got.starts, got.ends, got.n);
	}
	// Noise alone, 4 seconds: no call
	air_n = 0;
	air_noise(19200);
	modulate(&ysf_air_mode.profile, 0);
	sample_tap(8000, 0, 3600, 2000, 0, 400);
	listen(0);
	CHECK(got.starts == 0, "noise: %u calls", got.starts);
}

// The table of weak signals: per noise, voice frames as sent, of those sent
static void table(unsigned runs)
{
	printf("  FM noise   DN right   VW right, and its corrected errors a frame\n");
	for (double s = 400; s <= 2000; s += 200) {
		unsigned ok[2] = { 0, 0 }, of[2] = { 0, 0 }, bits = 0, vwn = 0;

		for (unsigned i = 0; i < runs; i++)
			for (unsigned vw = 0; vw < 2; vw++) {
				one(vw, 3600, 200, 0, s, 0, 0);
				ok[vw] += right();
				of[vw] += nmade;
				if (vw) {
					bits += got.bad_bits;
					vwn += got.n;
				}
			}
		printf("  %6.0f    %6.1f %%   %6.1f %%   %.2f\n", s, 100.0 * ok[0] / of[0], 100.0 * ok[1] / of[1], vwn ? (double)bits / vwn : 0);
	}
}

// Samples from a file (signed 16 bit, 8000 a second: tests/emulator/signal.c, or a recording): what the receiver makes of them, a line
// for each change, and for each half second with voice. All its options, and the reasons a call was lost, are seen in it
static int play(const char *name, bool known, double gain)
{
	const ysf_engine_mem_t mem = { &work,
#if CONFIG_AIR_RX_ADAPT
		&adapt,
#endif
	};
	const ysf_engine_cfg_t cfg = { 0 };
	FILE *f = fopen(name, "rb");
	int16_t s[256];
	size_t n;
	uint64_t at = 0, half = 0;
	unsigned starts = 0, ends = 0, tone = 0, voices = 0, bad = 0;

	if (f == NULL)
		return 2;
	level_known = known;
	CHECK(ysf_engine_begin(&eng, &provider, &cfg, &hooks, NULL, &mem), "the engine begins");
	while ((n = fread(s, 2, 256, f)) > 0) {
		air_softmodem_adapt_view_t v;
		for (size_t i = 0; i < n; i++)
			s[i] = (int16_t)lround(s[i] * gain);
		air_softmodem_rx(&modem, s, (uint16_t)n, (uint32_t)(at * 125));
		at += n;
		air_softmodem_adapt_get(&v);
		if (got.starts != starts || got.ends != ends || v.tone_dhz != tone || at / 4000 != half) {
			if (got.starts != starts || got.ends != ends || v.tone_dhz != tone || got.n != voices)
				printf("%.2f s: calls %u, ended %u, voice frames %u more, %u bits corrected, tone %u, picked %u of %u blocks, equalizer "
				       "reset %u times\n", (double)at / 8000, got.starts, got.ends, got.n - voices, got.bad_bits - bad, v.tone_dhz,
				       v.tone_picks, v.tone_blocks, v.eq_resets);
			voices = got.n;
			bad = got.bad_bits;
			half = at / 4000;
		}
		starts = got.starts;
		ends = got.ends;
		tone = v.tone_dhz;
		if (got.n > VMAX - 50)
			got.n = voices = 0;
	}
	ysf_engine_end(&eng);
	fclose(f);
	return 0;
}

int main(int argc, char **argv)
{
	level_known = true;
	if (argc > 2 && !strcmp(argv[1], "play"))
		return play(argv[2], argc > 3 && atoi(argv[3]), argc > 4 ? atof(argv[4]) : 1);
	if (argc > 1) {
		rng_state += argc > 2 ? 7919u * (uint32_t)atoi(argv[2]) : 0;
		table((unsigned)atoi(argv[1]));
		return 0;
	}
	testClean();
	testHard();
	testOrder();
	printf("ysfSignalTest: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
