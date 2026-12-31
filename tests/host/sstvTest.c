// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// SSTV pictures (core/sstv/sstv_rx.h, docs/spec/sstv.md 6): every format from a test sender through a made-up radio path
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include "sstv_signal.h"

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static tx_image_t im;
static void make_image(void)	// bars of color, a ramp, fine lines, a round shape, lettering's edges
{
	for (int y = 0; y < 256; y++)
		for (int x = 0; x < 320; x++) {
			uint8_t *p = im.rgb[y][x];
			if (y < 64) {
				int b = x / 40;
				p[0] = b & 1 ? 235 : 20;
				p[1] = b & 2 ? 235 : 20;
				p[2] = b & 4 ? 235 : 20;
			} else if (y < 110) {
				p[0] = p[1] = p[2] = (uint8_t)(x * 255 / 319);
			} else {
				double r = hypot(x - 160, y - 180);
				p[0] = r < 50 ? 230 : (uint8_t)(60 + y / 3);
				p[1] = r < 50 ? 120 : (uint8_t)(110 + x / 4);
				p[2] = r < 50 ? 40 : (uint8_t)(200 - x / 3);
				if (x > 250 && y > 140 && (x / 4 + y / 8) % 2)
					p[0] = p[1] = p[2] = 240;
			}
		}
}

static uint8_t got[256][320][3];	// Y, Cb, Cr
static uint8_t last_serial;
static void take(sstv_rx_t *s)
{
	uint8_t serial;
	uint16_t row;
	const uint8_t *p;
	while ((p = sstv_rx_pair(s, &serial, &row)) != NULL) {
		last_serial = serial;
		for (int r = 0; r < 2 && row + r < 256; r++)
			for (int x = 0; x < 320; x++) {
				got[row + r][x][0] = p[r * 320 + x];
				got[row + r][x][1] = p[640 + x / 2];
				got[row + r][x][2] = p[800 + x / 2];
			}
		sstv_rx_taken(s);
	}
}

static sstv_rx_t rx;
static void feed(const int16_t *pcm, size_t n)
{
	while (n != 0) {
		uint16_t k = n > 200 ? 200 : (uint16_t)n;
		sstv_rx_feed(&rx, pcm, k);
		take(&rx);
		pcm += k;
		n -= k;
	}
}

// How like the picture the rows are, in dB, brightness and color; sent is the row of the picture that row 0 is
static double like(int from, int to, int sent, int plane, int rows)
{
	double e = 0;
	int n = 0;
	for (int y = from; y < to; y++)
		for (int x = 0; x < 320; x++) {
			const uint8_t *a = im.rgb[(y + sent) < rows ? y + sent : rows - 1][x];
			double v = plane == 0 ? tx_y(a) : 0;
			if (plane != 0) {
				int y0 = (y + sent) & ~1, x0 = x & ~1;
				for (int k = 0; k < 4; k++) {
					const uint8_t *b = im.rgb[(y0 + k / 2) < rows ? y0 + k / 2 : rows - 1][x0 + k % 2];
					v += (plane == 1 ? tx_cb(b) : tx_cr(b)) / 4;
				}
			}
			e += (got[y][x][plane] - v) * (got[y][x][plane] - v);
			n++;
		}
	return n == 0 ? 0 : 10 * log10(255 * 255 / (e / n + 1e-3));
}

static void save(const char *name, int rows)
{
	FILE *f = fopen(name, "wb");
	fprintf(f, "P6 320 %d 255\n", rows);
	for (int y = 0; y < rows; y++)
		for (int x = 0; x < 320; x++) {
			double Y = 1.164 * (got[y][x][0] - 16), cb = got[y][x][1] - 128, cr = got[y][x][2] - 128;
			double c[3] = { Y + 1.596 * cr, Y - .392 * cb - .813 * cr, Y + 2.017 * cb };
			for (int k = 0; k < 3; k++)
				fputc((int)(c[k] < 0 ? 0 : c[k] > 255 ? 255 : c[k]), f);
		}
	fclose(f);
}

// One picture in its path: how like it is, 0 when there is none
static double one(uint8_t mode, const tx_path_t *p, int from, const char *file)
{
	tx_sound_t o = { 0 };
	size_t n;
	o.off = p->tone_off;
	tx_tone(&o, 300, .37);
	tx_picture(&o, &im, mode, from, 9999);
	tx_tone(&o, 400, from == 0 ? .8 : 14);
	int16_t *pcm = tx_air(&o, p, &n);
	sstv_rx_init(&rx);
	memset(got, 0, sizeof got);
	feed(pcm, n);
	free(pcm);
	free(o.s);
	int rows = sstv_mode_rows(mode);
	double y = 0;
	if (rx.ended.serial != 0 && rx.ended.rows > 8 && rx.ended.mode == mode) {
		y = like(0, rx.ended.rows & ~1, 0, 0, rows);
		if (file != NULL)
			save(file, rx.ended.rows);
	}
	return y;
}

static void say(const char *what, uint8_t m, double y)
{
	printf("%-24s %-11s rows %3u flags %u q %3u: Y %.1f\n", what, sstv_mode_name(m), rx.ended.rows, rx.ended.flags, rx.ended.quality, y);
}
// Pictures begun after their start: PD's 20 ms pulses are recognized by their distance
static void late(uint8_t m, double cnr, int from)
{
	tx_path_t p = TX_PATH;
	p.cnr_db = cnr;
	(void)one(m, &p, from, NULL);
	int lines = sstv_mode_rows(m) / (m == SSTV_PD90 ? 2 : 1), each = m == SSTV_PD90 ? 2 : 1;
	int rows = rx.ended.rows, first = lines * each - rows;
	double y = 0;
	int at = 0;
	for (int k = -4; k <= 4; k++) {		// which row of the picture its first one is
		double v = rows > 8 && first + k >= 0 ? like(0, rows & ~1, first + k, 0, sstv_mode_rows(m)) : 0;
		if (v > y) {
			y = v;
			at = k;
		}
	}
	printf("late from line %d at %.0f dB   %-9s rows %3d of %d flags %u: Y %.1f (%+d)\n", from, cnr, sstv_mode_name(rx.ended.mode), rows,
	       (lines - from) * each, rx.ended.flags, y, at);
}

// --- The checks ---
static void check_mode(uint8_t m)
{
	// Brightness as the sender's within so many dB: a clean signal, 12, 8 and 5 dB (FM's own noise begins to crackle at 10)
	static const uint8_t least[SSTV_MODES][4] = { { 35, 29, 25, 17 }, { 33, 30, 27, 19 }, { 37, 32, 28, 20 }, { 32, 27, 24, 17 }, { 34, 28, 25, 17 },
		{ 35, 32, 28, 21 }, { 30, 28, 26, 20 }, { 34, 31, 28, 21 }, { 31, 29, 27, 20 }, { 42, 38, 34, 22 } };
	static const double cnr[4] = { 99, 12, 8, 5 };
	int rows = sstv_mode_rows(m);
	for (int k = 0; k < 4; k++) {
		tx_path_t p = TX_PATH;
		p.cnr_db = cnr[k];
		double y = one(m, &p, 0, NULL);
		CHECK(rx.ended.rows == rows && rx.ended.flags == 0 && rx.dropped == 0 && y >= least[m][k]);
		if (y < least[m][k])
			say("weak", m, y);
		if (k == 0)
			CHECK(like(0, rows, 0, 1, rows) >= (m == SSTV_ROBOT36 ? 29 : 31) && like(0, rows, 0, 2, rows) >= (m == SSTV_ROBOT36 ? 28 : 32));
	}
	for (int k = 0; k < 11; k++) {
		tx_path_t p = TX_PATH;
		p.cnr_db = 12;
		double lose = 1.5;
		const char *w = "";
		switch (k) {
		case 0: p.clock = 1.0005; w = "clock"; break;
		case 1: p.clock = .997; lose = 3; w = "clock"; break;
		case 2: p.clock = 1.01; lose = 8; w = "clock"; break;
		case 3: p.shift = 2000; w = "off its frequency"; break;
		case 4: p.shift = -3500; p.level = 2000; lose = 2; w = "off its frequency"; break;
		case 5: p.level = 200; w = "quiet"; break;
		case 6: p.level = 30000; w = "loud"; break;
		case 7: p.ctcss = 141.3; lose = 7; w = "a tone under it"; break;
		case 8: p.flat = 1; w = "no emphasis"; break;
		case 9: p.tone_off = 20; lose = least[m][1] > 31 ? least[m][1] - 26 : 5; w = "tones off"; break;
		case 10: p.gap_at = 12; p.gap_s = 5; lose = 15; w = "gone for 5 s"; break;
		}
		double y = one(m, &p, 0, NULL);
		CHECK(rx.ended.rows == rows && rx.ended.flags == 0 && y >= least[m][1] - lose);
		if (rx.ended.rows != rows || y < least[m][1] - lose)
			say(w, m, y);
	}
	// Cut short: what came is kept, without the noise after it
	{
		tx_path_t p = TX_PATH;
		p.cnr_db = 12;
		tx_sound_t o = { 0 };
		size_t n;
		int lines = rows / (m == SSTV_PD90 ? 2 : 1);
		tx_tone(&o, 300, .2);
		tx_picture(&o, &im, m, 0, lines / 2);
		p.gap_at = (double)o.n / TX_FS;
		p.gap_s = 1000;
		tx_tone(&o, 400, 24);
		int16_t *pcm = tx_air(&o, &p, &n);
		sstv_rx_init(&rx);
		feed(pcm, n);
		CHECK(rx.ended.serial == 1 && rx.ended.flags == SSTV_CUT && abs((int)rx.ended.rows - rows / 2) <= 8 && !sstv_rx_receiving(&rx));
		CHECK(like(0, (rx.ended.rows & ~1) - 8, 0, 0, rows) >= least[m][1] - 2);
		if (rx.ended.flags != SSTV_CUT || abs((int)rx.ended.rows - rows / 2) > 8)
			printf("cut %s: serial %u rows %u flags %u q %u on %u lines %u good %u heard %u\n", sstv_mode_name(m), rx.ended.serial, rx.ended.rows, rx.ended.flags, rx.ended.quality, sstv_rx_receiving(&rx), rx.trk_line, rx.good_line, rx.heard_all);
		free(pcm);
		free(o.s);
	}
	// Begun after its start: PD
	if (m <= SSTV_PD180) {
		tx_path_t p = TX_PATH;
		p.cnr_db = 8;
		(void)one(m, &p, 30, NULL);
		int each = m == SSTV_PD90 ? 2 : 1, lost = rows - 30 * each - rx.ended.rows;
		CHECK(rx.ended.mode == m && rx.ended.flags == SSTV_LATE && lost >= 0 && lost <= 4 * each);
		CHECK(like(0, rx.ended.rows & ~1, rows - rx.ended.rows, 0, rows) >= least[m][2] - 2);
	}
}

// Noise, voice like sounds, tunes, tones at the formats' own frequencies, silence, in turns
static int16_t *mixed(uint32_t seed, size_t n)
{
	static const double own[] = { 1100, 1200, 1300, 1500, 1900, 2300, 1200, 1900 };
	int16_t *out = malloc(n * sizeof *out);
	double a[4] = { 0 }, ph[4] = { 0 }, f[4] = { 0 }, lp = 0;
	uint32_t left = 0;
	int kind = 0;
	tx_seed = seed;
	for (size_t i = 0; i < n; i++) {
		if (left == 0) {
			tx_gauss();
			kind = (int)(tx_seed >> 8) % 6;
			left = 400 + (tx_seed >> 12) % (kind == 0 ? 16000 : 2400);
			for (int k = 0; k < 4; k++) {
				tx_gauss();
				double u = (tx_seed >> 8) / 16777216.0;
				f[k] = kind == 1 ? (100 + 120 * u) * (k == 0 ? 1 : k == 1 ? 5 + 3 * u : k == 2 ? 12 : 18) :
				       kind == 2 ? 220 * pow(2, floor(u * 40) / 12) : own[(tx_seed >> 9) % 8];
				a[k] = kind == 3 ? (k == 0) : (.2 + u) / 2;
			}
		}
		left--;
		double x = 0;
		if (kind == 0)
			x = tx_gauss() * .5;
		else if (kind != 5) {
			for (int k = 0; k < 4; k++) {
				ph[k] += 2 * M_PI * f[k] / 8000;
				x += a[k] * sin(ph[k]);
			}
			x += kind == 4 ? tx_gauss() * .2 : 0;
		}
		lp += .5 * (x - lp);
		out[i] = (int16_t)(lp * 6000);
	}
	return out;
}

static void check_none(void)
{
	// Codes that are no format of ours, and one with a wrong parity
	for (int code = 0; code < 128; code++) {
		bool ours = false;
		for (int m = 0; m < SSTV_MODES; m++)
			ours |= tx_codes[m] == code;
		for (int bad = 0; bad < 2; bad++) {
			if (ours && !bad)
				continue;
			tx_path_t p = TX_PATH;
			tx_sound_t o = { 0 };
			size_t n;
			tx_code(&o, (uint8_t)code, bad);
			tx_tone(&o, 1500, .1);
			int16_t *pcm = tx_air(&o, &p, &n);
			sstv_rx_init(&rx);
			feed(pcm, n);
			CHECK(rx.now.serial == 0);
			if (rx.now.serial != 0)
				printf("code %d%s taken for %s\n", code, bad ? ", wrong parity," : "", sstv_mode_name(rx.now.mode));
			free(pcm);
			free(o.s);
		}
	}
	// Two hours of noise, tones, tunes and voice like sounds, many at the formats' own frequencies
	for (uint32_t seed = 101; seed < 105; seed++) {
		size_t n = 30u * 60u * 8000u;
		int16_t *pcm = mixed(seed, n);
		sstv_rx_init(&rx);
		feed(pcm, n);
		sstv_rx_stop(&rx);
		CHECK(rx.ended.rows == 0);
		free(pcm);
	}
	// Anything at all, at every level: the queue and the counts stay in their bounds
	sstv_rx_init(&rx);
	for (uint32_t i = 0; i < 4000000u; i++) {
		tx_seed = tx_seed * 1664525u + 1013904223u;
		int kind = (int)(i / 100000u % 3u);
		int16_t v = kind == 0 ? (int16_t)(tx_seed >> 16) : kind == 1 ? ((tx_seed >> 30 & 1u) ? 32767 : -32768) : 0;
		sstv_rx_feed(&rx, &v, 1);
		if (i % 5000u == 0 && (i & 0x40000u))
			take(&rx);
	}
	CHECK((uint8_t)(rx.head - rx.tail) < SSTV_QUEUE);
}

// One after the other, one in the other's place, stopped, nobody takes the rows
static void check_order(void)
{
	tx_path_t p = TX_PATH;
	p.cnr_db = 14;
	tx_sound_t o = { 0 };
	size_t n;
	tx_picture(&o, &im, SSTV_ROBOT36, 0, 999);
	tx_picture(&o, &im, SSTV_MARTIN2, 0, 60);	// cut by the next
	tx_picture(&o, &im, SSTV_SCOTTIE2, 0, 999);
	tx_picture(&o, &im, SSTV_PD90, 0, 40);
	int16_t *pcm = tx_air(&o, &p, &n);
	sstv_rx_init(&rx);
	sstv_info_t seen[5];
	int k = 0;
	uint8_t was = 0;
	for (size_t i = 0; i < n; i += 100) {
		feed(pcm + i, n - i < 100 ? n - i : 100);
		if (rx.ended.serial != was && k < 5) {
			was = rx.ended.serial;
			seen[k++] = rx.ended;
		}
	}
	CHECK(k == 3);
	for (int i = 0; i < k; i++)
		printf("in turn: %s %u rows, flags %u\n", sstv_mode_name(seen[i].mode), seen[i].rows, seen[i].flags);
	CHECK(seen[0].mode == SSTV_ROBOT36 && seen[0].rows == 240 && seen[0].flags == 0);
	CHECK(seen[1].mode == SSTV_MARTIN2 && seen[1].rows >= 58 && seen[1].rows <= 62 && seen[1].flags == SSTV_CUT);
	CHECK(seen[2].mode == SSTV_SCOTTIE2 && seen[2].rows == 256 && seen[2].flags == 0);
	CHECK(sstv_rx_receiving(&rx) && rx.now.mode == SSTV_PD90 && rx.now.rows >= 70);
	sstv_rx_stop(&rx);
	CHECK(!sstv_rx_receiving(&rx) && rx.ended.serial == 4 && rx.ended.flags == SSTV_CUT && rx.ended.rows >= 70);
	sstv_rx_stop(&rx);
	CHECK(rx.ended.serial == 4);
	// Nobody takes them: the first three pairs wait whole, the rest are counted
	sstv_rx_init(&rx);
	size_t m = 40u * 8000u;
	for (size_t i = 0; i < m; i += 200)
		sstv_rx_feed(&rx, pcm + i, 200);
	uint8_t serial;
	uint16_t row;
	for (int i = 0; i < 3; i++) {
		CHECK(sstv_rx_pair(&rx, &serial, &row) != NULL && serial == 1 && row == 2 * i);
		sstv_rx_taken(&rx);
	}
	CHECK(sstv_rx_pair(&rx, &serial, &row) == NULL && rx.dropped > 100);
	free(pcm);
	free(o.s);
}

int main(int argc, char **argv)
{
	make_image();
	(void)argc;
	(void)argv;
	printf("state %u bytes\n", (unsigned)sizeof(sstv_rx_t));
	if (argc > 1 && strcmp(argv[1], "table") == 0) {
		static const double cnr[] = { 99, 14, 12, 10, 9, 8, 7, 6, 5, 4, 3 };
		int only = argc > 2 ? atoi(argv[2]) : -1;
		for (uint8_t m = 0; m < SSTV_MODES; m++) {
			if (only >= 0 && m != only)
				continue;
			printf("%-11s", sstv_mode_name(m));
			for (unsigned k = 0; k < sizeof cnr / sizeof cnr[0]; k++) {
				tx_path_t p = TX_PATH;
				p.cnr_db = cnr[k];
				if (argc > 3)
					p.clock = 1 + atof(argv[3]) / 1e6;
				if (argc > 4)
					p.shift = atof(argv[4]);
				tx_seed = 7 * k + m + 1;
				char name[40];
				snprintf(name, sizeof name, "out/sstv_%u_%.0f.ppm", m, cnr[k]);
				double y = one(m, &p, 0, name);
				printf(" %2.0f:%4.1f/%3u%s", cnr[k], y, rx.ended.rows, rx.ended.flags ? "*" : " ");
				fflush(stdout);
			}
			printf("\n");
		}
		return 0;
	}
	if (argc > 1 && strcmp(argv[1], "hard") == 0) {
		uint8_t m = (uint8_t)atoi(argv[2]);
		static const double ppm[] = { -10000, -3000, -300, 300, 3000, 10000 };
		char what[40];
		for (int k = 0; k < 6; k++) {
			tx_path_t p = TX_PATH;
			p.cnr_db = 12;
			p.clock = 1 + ppm[k] / 1e6;
			snprintf(what, sizeof what, "clock %+.0f ppm", ppm[k]);
			say(what, m, one(m, &p, 0, NULL));
		}
		for (int k = 0; k < 9; k++) {
			tx_path_t p = TX_PATH;
			p.cnr_db = 12;
			const char *w = "";
			switch (k) {
			case 0: p.shift = 2000; w = "2 kHz off"; break;
			case 1: p.shift = -3500; p.level = 2000; w = "3.5 kHz off"; break;
			case 2: p.level = 200; w = "quiet"; break;
			case 3: p.level = 30000; w = "loud"; break;
			case 4: p.ctcss = 141.3; w = "a tone under it"; break;
			case 5: p.flat = 1; w = "no emphasis"; break;
			case 6: p.dev = 5000; w = "5 kHz deviation"; break;
			case 7: p.tone_off = 20; w = "tones 20 Hz off"; break;
			case 8: p.gap_at = 12; p.gap_s = 5; w = "gone for 5 s"; break;
			}
			say(w, m, one(m, &p, 0, NULL));
		}
		return 0;
	}
	if (argc > 1 && strcmp(argv[1], "late") == 0) {
		uint8_t m = (uint8_t)atoi(argv[2]);
		static const double cnr[] = { 99, 10, 8, 6, 5, 4 };
		for (int k = 0; k < 6; k++)
			late(m, cnr[k], 40);
		return 0;
	}
	if (argc > 1 && strcmp(argv[1], "false") == 0) {	// hours of what is no picture: false <seed> <minutes>
		uint32_t seed = (uint32_t)atoi(argv[2]);
		size_t n = (size_t)atoi(argv[3]) * 60u * 8000u;
		int16_t *pcm = mixed(seed, n);
		uint32_t pictures = 0, was = 0;
		sstv_rx_init(&rx);
		for (size_t i = 0; i < n; i++) {
			feed(pcm + i, 1);
			if (rx.now.serial != was) {
				was = rx.now.serial;
				pictures++;
			}
			if (rx.ended.rows != 0) {
				printf("a false picture: %s %u rows flags %u q %u\n", sstv_mode_name(rx.ended.mode), rx.ended.rows, rx.ended.flags, rx.ended.quality);
				rx.ended.rows = 0;
			}
		}
		printf("seed %u: %u min, begun %u\n", (unsigned)seed, (unsigned)(n / 480000u), (unsigned)pictures);
		return 0;
	}
	// The checks, a process for each format and one for what is no picture
	pid_t who[SSTV_MODES + 2];
	for (int k = 0; k < SSTV_MODES + 2; k++) {
		fflush(stdout);
		if ((who[k] = fork()) == 0) {
			if (k < SSTV_MODES)
				check_mode((uint8_t)k);
			else if (k == SSTV_MODES)
				check_none();
			else
				check_order();
			fflush(stdout);
			_exit(failures > 250 ? 250 : failures);
		}
	}
	for (int k = 0; k < SSTV_MODES + 2; k++) {
		int st = 0;
		waitpid(who[k], &st, 0);
		if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
			failures++;
	}
	printf(failures ? "FAILED: %d of the parts\n" : "PASSED\n", failures);
	return failures != 0;
}
